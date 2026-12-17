#!/usr/bin/env python3
"""Drive a curses build of Cataclysm in tmux, for automated playtests.

The game runs in a detached tmux session with CATA_AVAILABLE_KEYS_JSON set and
--no-blinking, so every input prompt rewrites a JSON file that lists the actions it
accepts and bumps a sequence number. Each key sent through this script waits for the
next prompt, then prints the screen.

    cdda_tmux.py start [--seed TEXT] [--binary PATH] [--userdir DIR] [-- GAME_ARGS...]
    cdda_tmux.py send KEY... [--timeout S] [--quiet]
    cdda_tmux.py type TEXT [--timeout S] [--quiet]
    cdda_tmux.py screen
    cdda_tmux.py actions
    cdda_tmux.py stop

KEY is a tmux key name: a single character, Enter, Escape, Up, Down, Left, Right,
PageUp, PageDown, Tab, BSpace, F1, C-c and so on. Needs tmux, so it runs on Linux,
macOS and WSL but not natively on Windows. See .agents/skills/curses-playtest/SKILL.md.
"""

import argparse
import json
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import List, Optional

REPO_ROOT = Path(__file__).resolve().parents[2]
STATE_ROOT = Path(tempfile.gettempdir()) / "cdda-playtest"


def state_dir(session: str) -> Path:
    return STATE_ROOT / session


def keys_path(session: str) -> Path:
    return state_dir(session) / "keys.json"


def tmux(*args: str, capture: bool = False, check: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(["tmux", *args], check=check, text=True,
                          stdout=subprocess.PIPE if capture else None,
                          stderr=subprocess.PIPE if not check else None)


def session_alive(session: str) -> bool:
    if tmux("has-session", "-t", session, check=False).returncode != 0:
        return False
    dead = tmux("display-message", "-p", "-t", session, "#{pane_dead}",
                capture=True, check=False).stdout.strip()
    return dead != "1"


def read_keys(session: str) -> Optional[dict]:
    try:
        with open(keys_path(session), encoding="utf-8") as stream:
            return json.load(stream)
    except (OSError, ValueError):
        return None


def sequence(session: str) -> int:
    data = read_keys(session)
    return int(data.get("sequence", 0)) if data else 0


def capture(session: str) -> str:
    return tmux("capture-pane", "-p", "-t", session, capture=True).stdout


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


def wait_for_prompt(session: str, after: int, timeout: float) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if sequence(session) > after:
            return True
        if not session_alive(session):
            return False
        time.sleep(0.05)
    return False


def wait_for_key(session: str, before: Optional[dict], timeout: float) -> bool:
    """Wait until the game has handled a key sent while `before` was the current prompt.

    A prompt with a timeout (the main map redraws every 125 ms) can time out and start the
    next prompt between reading the file and sending the key, and that prompt reads the key.
    So the first new prompt proves the key was handled only if it waits for a key or is in
    another context; otherwise wait for one more.
    """
    if before is None:
        return wait_for_prompt(session, 0, timeout)
    start = int(before["sequence"])
    timed = int(before.get("timeout_ms", -1)) >= 0
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        data = read_keys(session) or before
        current = int(data["sequence"])
        if current > start + 1:
            return True
        if current > start and (not timed or int(data["timeout_ms"]) < 0
                                or data["category"] != before["category"]):
            return True
        if not session_alive(session):
            return False
        time.sleep(0.05)
    return False


def report(session: str, ok: bool, quiet: bool) -> int:
    screen = settled_screen(session)
    data = read_keys(session) or {}
    if not quiet:
        sys.stdout.write(screen)
    if not session_alive(session):
        print(f"[game exited; last screen above, user dir {state_dir(session) / 'user'}]",
              file=sys.stderr)
        return 3
    if not ok:
        print("[timed out waiting for the next prompt]", file=sys.stderr)
        return 2
    print(f"[prompt {data.get('sequence')} category={data.get('category')} "
          f"timeout_ms={data.get('timeout_ms')}]", file=sys.stderr)
    return 0


def cmd_start(args: argparse.Namespace) -> int:
    if shutil.which("tmux") is None:
        print("tmux is not installed", file=sys.stderr)
        return 1
    session = args.session
    if tmux("has-session", "-t", session, check=False).returncode == 0:
        print(f"session {session} already exists; run stop first", file=sys.stderr)
        return 1
    binary = Path(args.binary).resolve()
    if not binary.exists():
        print(f"{binary} not found; build it with make TILES=0", file=sys.stderr)
        return 1
    directory = state_dir(session)
    if directory.exists():
        shutil.rmtree(directory)
    directory.mkdir(parents=True)
    userdir = Path(args.userdir).resolve() if args.userdir else directory / "user"
    userdir.mkdir(parents=True, exist_ok=True)
    game_args = [str(binary), "--userdir", f"{userdir}/", "--no-blinking"]
    if args.seed is not None:
        game_args += ["--seed", args.seed]
    game_args += [arg for arg in args.game_args if arg != "--"]
    width, height = args.size.split("x")
    tmux("new-session", "-d", "-s", session, "-x", width, "-y", height, "-c", str(REPO_ROOT),
         "env", f"CATA_AVAILABLE_KEYS_JSON={keys_path(session)}", *game_args,
         ";", "set-option", "-t", session, "remain-on-exit", "on")
    ok = wait_for_prompt(session, 0, args.timeout)
    print(f"[session {session}, user dir {userdir}, keys {keys_path(session)}]", file=sys.stderr)
    return report(session, ok, args.quiet)


def cmd_send(args: argparse.Namespace) -> int:
    ok = True
    for key in args.keys:
        before = read_keys(args.session)
        tmux("send-keys", "-t", args.session, key)
        ok = wait_for_key(args.session, before, args.timeout)
        if not ok:
            break
    return report(args.session, ok, args.quiet)


def cmd_type(args: argparse.Namespace) -> int:
    # One character per prompt: sent together, a repeated letter can be lost.
    ok = True
    for char in args.text:
        before = read_keys(args.session)
        tmux("send-keys", "-t", args.session, "-l", char)
        ok = wait_for_key(args.session, before, args.timeout)
        if not ok:
            break
    return report(args.session, ok, args.quiet)


def cmd_screen(args: argparse.Namespace) -> int:
    sys.stdout.write(settled_screen(args.session))
    return 0


def cmd_actions(args: argparse.Namespace) -> int:
    data = read_keys(args.session)
    if data is None:
        print("no prompt recorded yet", file=sys.stderr)
        return 1
    print(f"prompt {data['sequence']}  category {data['category']}  timeout_ms "
          f"{data['timeout_ms']}  any_input {data['any_input']}")
    for action in data["actions"]:
        keys = action["keys"] + [key for key in action["keycodes"] if key not in action["keys"]]
        print(f"{action['id']:<32} {', '.join(keys) or '-':<24} {action['name']}")
    return 0


def cmd_stop(args: argparse.Namespace) -> int:
    tmux("kill-session", "-t", args.session, check=False)
    print(f"[stopped; files kept in {state_dir(args.session)}]", file=sys.stderr)
    return 0


def main(argv: List[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--session", default="cdda", help="tmux session name (default cdda)")
    sub = parser.add_subparsers(dest="command", required=True)

    start = sub.add_parser("start", help="launch the game and wait for the first prompt")
    start.add_argument("--binary", default=str(REPO_ROOT / "cataclysm"))
    start.add_argument("--userdir", help="user directory (default: fresh one in the state dir)")
    start.add_argument("--seed", help="RNG seed text, passed to --seed")
    start.add_argument("--size", default="120x40", help="terminal size, WIDTHxHEIGHT")
    start.add_argument("--timeout", type=float, default=120.0)
    start.add_argument("--quiet", action="store_true")
    start.add_argument("game_args", nargs=argparse.REMAINDER,
                       help="after --, extra arguments for the game")
    start.set_defaults(func=cmd_start)

    send = sub.add_parser("send", help="send keys one at a time, waiting for each prompt")
    send.add_argument("keys", nargs="+")
    send.add_argument("--timeout", type=float, default=15.0, help="seconds to wait per key")
    send.add_argument("--quiet", action="store_true", help="do not print the screen")
    send.set_defaults(func=cmd_send)

    type_ = sub.add_parser("type", help="type literal text into a text field")
    type_.add_argument("text")
    type_.add_argument("--timeout", type=float, default=15.0)
    type_.add_argument("--quiet", action="store_true")
    type_.set_defaults(func=cmd_type)

    sub.add_parser("screen", help="print the screen").set_defaults(func=cmd_screen)
    sub.add_parser("actions", help="list the actions the current prompt accepts").set_defaults(
        func=cmd_actions)
    sub.add_parser("stop", help="end the session").set_defaults(func=cmd_stop)

    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
