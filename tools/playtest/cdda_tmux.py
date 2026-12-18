#!/usr/bin/env python3
"""Drive a curses build of Cataclysm in tmux, for automated playtests.

The game runs in a detached tmux session, on this script's own tmux socket, with
CATA_AVAILABLE_KEYS_JSON set and --no-blinking. Every input prompt rewrites a JSON file
that lists the actions it accepts and counts prompts, accepted inputs and ignored keys.
Each key sent through this script waits until the game has accepted it (or ignored it),
then prints the screen.

    cdda_tmux.py start [--seed TEXT] [--binary PATH] [--userdir DIR] [--lang ID] [-- GAME_ARGS...]
    cdda_tmux.py send KEY... [--timeout S] [--quiet]
    cdda_tmux.py act ACTION_ID... [--timeout S] [--quiet]
    cdda_tmux.py type TEXT [--timeout S] [--quiet]
    cdda_tmux.py screen
    cdda_tmux.py actions
    cdda_tmux.py stop

KEY is a tmux key name: a single character, Enter, Escape, Up, Down, Left, Right,
PageUp, PageDown, Tab, BSpace, F1, C-c and so on. ACTION_ID is an id from `actions`.
Exit status: 0 handled, 1 usage error, 2 timed out, 3 game exited, 4 key ignored.
Needs tmux, so it runs on Linux, macOS and WSL but not natively on Windows.
See .agents/skills/curses-playtest/SKILL.md.
"""

import argparse
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Dict, List, Optional

REPO_ROOT = Path(__file__).resolve().parents[2]
STATE_ROOT = Path(tempfile.gettempdir()) / "cdda-playtest"
# A tmux server of our own, so these commands never see or stop anyone else's sessions.
TMUX_SOCKET = "cdda-playtest"
SESSION_NAME = re.compile(r"[A-Za-z0-9][A-Za-z0-9_-]{0,31}")

HANDLED, USAGE, TIMED_OUT, EXITED, IGNORED = 0, 1, 2, 3, 4

# Key names from the game's dump (input_event::short_description) that tmux spells differently.
TMUX_KEY_NAMES: Dict[str, str] = {
    "RETURN": "Enter", "KEYPAD_ENTER": "Enter", "ESC": "Escape", "TAB": "Tab", "BACKTAB": "BTab",
    "SPACE": "Space", "BACKSPACE": "BSpace", "DELETE": "DC", "INSERT": "IC", "HOME": "Home",
    "END": "End", "PPAGE": "PageUp", "NPAGE": "PageDown", "UP": "Up", "DOWN": "Down",
    "LEFT": "Left", "RIGHT": "Right",
}


class UsageError(Exception):
    pass


def check_session_name(session: str) -> str:
    if not SESSION_NAME.fullmatch(session):
        raise UsageError(f"invalid session name {session!r}: use 1-32 letters, digits, - or _, "
                         "starting with a letter or digit")
    return session


def state_root() -> Path:
    """The private state directory, created if missing; refuses one that is not ours."""
    STATE_ROOT.mkdir(mode=0o700, exist_ok=True)
    info = os.lstat(STATE_ROOT)
    if stat.S_ISLNK(info.st_mode) or not stat.S_ISDIR(info.st_mode):
        raise UsageError(f"{STATE_ROOT} is not a plain directory")
    if hasattr(os, "getuid") and info.st_uid != os.getuid():
        raise UsageError(f"{STATE_ROOT} belongs to another user")
    return STATE_ROOT


def session_dir(session: str) -> Path:
    directory = state_root() / check_session_name(session)
    if directory.resolve().parent != STATE_ROOT.resolve():
        raise UsageError(f"{directory} is outside {STATE_ROOT}")
    return directory


def run_dir(session: str) -> Path:
    """The current run's directory, as recorded by the last start."""
    pointer = session_dir(session) / "current"
    try:
        run = Path(pointer.read_text(encoding="utf-8").strip())
    except OSError:
        raise UsageError(f"no run recorded for session {session}; use start first") from None
    if run.parent != session_dir(session):
        raise UsageError(f"{pointer} points outside {session_dir(session)}")
    return run


def keys_path(session: str) -> Path:
    return run_dir(session) / "keys.json"


def tmux(*args: str, capture: bool = False, check: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(["tmux", "-L", TMUX_SOCKET, *args], check=check, text=True,
                          stdout=subprocess.PIPE if capture else None,
                          stderr=subprocess.PIPE if not check else None)


def pane(session: str) -> str:
    """Target for the session's pane; `=` asks tmux for an exact name match."""
    return f"={session}:"


def session_exists(session: str) -> bool:
    return tmux("has-session", "-t", f"={session}", check=False).returncode == 0


def session_alive(session: str) -> bool:
    if not session_exists(session):
        return False
    dead = tmux("display-message", "-p", "-t", pane(session), "#{pane_dead}",
                capture=True, check=False).stdout.strip()
    return dead != "1"


def read_keys(session: str) -> Optional[dict]:
    try:
        with open(keys_path(session), encoding="utf-8") as stream:
            return json.load(stream)
    except (OSError, ValueError):
        return None


def capture(session: str) -> str:
    return tmux("capture-pane", "-p", "-t", pane(session), capture=True).stdout


def settled_screen(session: str, limit: float = 2.0) -> str:
    """Capture until two captures 100 ms apart match, so a half-drawn frame is not read."""
    deadline = time.monotonic() + limit
    last = capture(session)
    while time.monotonic() < deadline:
        time.sleep(0.1)
        current = capture(session)
        if current == last:
            return current
        last = current
    return last


def wait_for_first_prompt(session: str, timeout: float) -> int:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        data = read_keys(session)
        if data is not None and int(data.get("sequence", 0)) > 0:
            return HANDLED
        if not session_alive(session):
            return EXITED
        time.sleep(0.05)
    return TIMED_OUT


def wait_for_key(session: str, before: dict, timeout: float) -> int:
    """Wait until the game accepts or ignores a key sent while `before` was current.

    The game counts inputs that an input wait accepted (`input_sequence`) apart from waits
    that started (`sequence`), which the main map's 125 ms redraw timer also raises, and
    from keys that the context had no action for (`ignored_inputs`). `input_sequence` is
    written at the start of the next wait, after the input's action has run.
    """
    if "input_sequence" not in before:
        raise UsageError("this cataclysm binary does not report input_sequence; rebuild it")
    accepted = int(before["input_sequence"])
    ignored = int(before["ignored_inputs"])
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        data = read_keys(session)
        if data is not None:
            if int(data["input_sequence"]) > accepted:
                return HANDLED
            if int(data["ignored_inputs"]) > ignored:
                return IGNORED
        if not session_alive(session):
            return EXITED
        time.sleep(0.05)
    return TIMED_OUT


def current_prompt(session: str) -> dict:
    data = read_keys(session)
    if data is None:
        raise UsageError(f"no prompt recorded for session {session}")
    return data


def report(session: str, status: int, quiet: bool) -> int:
    screen = settled_screen(session) if session_exists(session) else ""
    data = read_keys(session) or {}
    if not quiet:
        sys.stdout.write(screen)
    if status == EXITED or not session_alive(session):
        print(f"[game exited; last screen above, run dir {run_dir(session)}]", file=sys.stderr)
        return EXITED
    if status == TIMED_OUT:
        print("[timed out: no input accepted yet; the game may still be busy]", file=sys.stderr)
    elif status == IGNORED:
        print(f"[key ignored: no action for it in {data.get('category')}]", file=sys.stderr)
    print(f"[prompt {data.get('sequence')} category={data.get('category')} "
          f"timeout_ms={data.get('timeout_ms')} last_action={data.get('last_action')}]",
          file=sys.stderr)
    return status


def send_keys(session: str, keys: List[List[str]], timeout: float) -> int:
    """Send each key (a list of send-keys arguments) and wait for the game to handle it."""
    status = HANDLED
    for key in keys:
        before = current_prompt(session)
        tmux("send-keys", "-t", pane(session), *key)
        status = wait_for_key(session, before, timeout)
        if status != HANDLED:
            break
    return status


def tmux_key_for(action: dict) -> Optional[str]:
    """A tmux key name that triggers the action, from its unmodified key bindings."""
    for name in action.get("keys", []):
        if name in TMUX_KEY_NAMES:
            return TMUX_KEY_NAMES[name]
        if re.fullmatch(r"F[0-9]{1,2}", name):
            return name
        if len(name) == 1:
            return name
    return None


def seed_language(userdir: Path, lang: str) -> None:
    """Give a user directory without options a language, so a LOCALIZE build skips its
    language menu. The game shows that menu when no language is set and the locale names
    none it knows, as with LANG=C.UTF-8."""
    options = userdir / "config" / "options.json"
    if not lang or options.exists():
        return
    options.parent.mkdir(parents=True, exist_ok=True)
    options.write_text(json.dumps([{"name": "USE_LANG", "value": lang}]) + "\n",
                       encoding="utf-8")


def cmd_start(args: argparse.Namespace) -> int:
    if shutil.which("tmux") is None:
        raise UsageError("tmux is not installed")
    session = check_session_name(args.session)
    if session_exists(session):
        raise UsageError(f"session {session} already exists; run stop first")
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        raise UsageError(f"{binary} not found; build it with make TILES=0")
    directory = session_dir(session)
    directory.mkdir(mode=0o700, exist_ok=True)
    # Each start gets a new run directory; earlier runs stay for inspection.
    run = Path(tempfile.mkdtemp(prefix="run-", dir=directory))
    if args.userdir:
        userdir = Path(args.userdir).resolve()
        if userdir.exists() and any(userdir.iterdir()) and not args.reuse_userdir:
            raise UsageError(f"{userdir} is not empty; pass --reuse-userdir to play in it")
    else:
        userdir = run / "user"
    userdir.mkdir(parents=True, exist_ok=True)
    seed_language(userdir, args.lang)
    (directory / "current").write_text(f"{run}\n", encoding="utf-8")
    game_args = [str(binary), "--userdir", f"{userdir}/", "--no-blinking"]
    if args.seed is not None:
        game_args += ["--seed", args.seed]
    game_args += [arg for arg in args.game_args if arg != "--"]
    width, height = args.size.split("x")
    tmux("new-session", "-d", "-s", session, "-x", width, "-y", height, "-c", str(REPO_ROOT),
         "env", f"CATA_AVAILABLE_KEYS_JSON={run / 'keys.json'}", *game_args,
         ";", "set-option", "-w", "-t", pane(session), "remain-on-exit", "on")
    status = wait_for_first_prompt(session, args.timeout)
    print(f"[session {session}, run dir {run}, user dir {userdir}]", file=sys.stderr)
    return report(session, status, args.quiet)


def cmd_send(args: argparse.Namespace) -> int:
    status = send_keys(args.session, [[key] for key in args.keys], args.timeout)
    return report(args.session, status, args.quiet)


def cmd_act(args: argparse.Namespace) -> int:
    status = HANDLED
    for action_id in args.action_ids:
        actions = {action["id"]: action for action in current_prompt(args.session)["actions"]}
        if action_id not in actions:
            raise UsageError(f"{action_id} is not an action of the current prompt; see actions")
        key = tmux_key_for(actions[action_id])
        if key is None:
            raise UsageError(f"{action_id} has no key this script can send; use send")
        status = send_keys(args.session, [[key]], args.timeout)
        if status != HANDLED:
            break
    return report(args.session, status, args.quiet)


def cmd_type(args: argparse.Namespace) -> int:
    # One character per wait: sent together, a repeated letter can be lost.
    status = send_keys(args.session, [["-l", char] for char in args.text], args.timeout)
    return report(args.session, status, args.quiet)


def cmd_screen(args: argparse.Namespace) -> int:
    if not session_exists(args.session):
        raise UsageError(f"no session {args.session}")
    sys.stdout.write(settled_screen(args.session))
    return HANDLED


def cmd_actions(args: argparse.Namespace) -> int:
    data = current_prompt(args.session)
    print(f"prompt {data['sequence']}  category {data['category']}  timeout_ms "
          f"{data['timeout_ms']}  any_input {data['any_input']}  last_action {data['last_action']}")
    for action in data["actions"]:
        keys = action["keys"] + [key for key in action["keycodes"] if key not in action["keys"]]
        print(f"{action['id']:<32} {', '.join(keys) or '-':<24} {action['name']}")
    return HANDLED


def cmd_stop(args: argparse.Namespace) -> int:
    session = check_session_name(args.session)
    tmux("kill-session", "-t", f"={session}", check=False)
    print(f"[stopped; runs kept in {session_dir(session)}]", file=sys.stderr)
    return HANDLED


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--session", default="cdda", help="session name (default cdda)")
    sub = parser.add_subparsers(dest="command", required=True)

    start = sub.add_parser("start", help="launch the game and wait for the first prompt")
    start.add_argument("--binary", default=str(REPO_ROOT / "cataclysm"))
    start.add_argument("--userdir", help="user directory (default: a fresh one in the run dir)")
    start.add_argument("--reuse-userdir", action="store_true",
                       help="allow a --userdir that already has files in it")
    start.add_argument("--lang", default="en",
                       help="language for a user directory without options.json (default en, "
                            "American English); empty to leave it unset")
    start.add_argument("--seed", help="RNG seed text, passed to --seed")
    start.add_argument("--size", default="120x40", help="terminal size, WIDTHxHEIGHT")
    start.add_argument("--timeout", type=float, default=120.0)
    start.add_argument("--quiet", action="store_true")
    start.add_argument("game_args", nargs=argparse.REMAINDER,
                       help="after --, extra arguments for the game")
    start.set_defaults(func=cmd_start)

    send = sub.add_parser("send", help="send keys one at a time, waiting for each")
    send.add_argument("keys", nargs="+")
    send.add_argument("--timeout", type=float, default=15.0, help="seconds to wait per key")
    send.add_argument("--quiet", action="store_true", help="do not print the screen")
    send.set_defaults(func=cmd_send)

    act = sub.add_parser("act", help="press the key bound to each action id")
    act.add_argument("action_ids", nargs="+")
    act.add_argument("--timeout", type=float, default=15.0, help="seconds to wait per action")
    act.add_argument("--quiet", action="store_true")
    act.set_defaults(func=cmd_act)

    type_ = sub.add_parser("type", help="type literal text into a text field")
    type_.add_argument("text")
    type_.add_argument("--timeout", type=float, default=15.0)
    type_.add_argument("--quiet", action="store_true")
    type_.set_defaults(func=cmd_type)

    sub.add_parser("screen", help="print the screen").set_defaults(func=cmd_screen)
    sub.add_parser("actions", help="list the actions the current prompt accepts").set_defaults(
        func=cmd_actions)
    sub.add_parser("stop", help="end the session").set_defaults(func=cmd_stop)
    return parser


def main(argv: List[str]) -> int:
    args = build_parser().parse_args(argv)
    try:
        check_session_name(args.session)
        return args.func(args)
    except UsageError as err:
        print(f"cdda_tmux.py: {err}", file=sys.stderr)
        return USAGE
    except subprocess.CalledProcessError as err:
        print(f"cdda_tmux.py: tmux failed: {' '.join(err.cmd)}", file=sys.stderr)
        return USAGE


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
