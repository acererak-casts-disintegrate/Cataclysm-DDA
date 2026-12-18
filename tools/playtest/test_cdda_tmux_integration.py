#!/usr/bin/env python3
"""Integration test: the real curses game, driven by the real cdda_tmux.py, in a real tmux.

The unit tests in test_cdda_tmux.py feed the driver hand-written dumps, so they cannot catch
the game's CATA_AVAILABLE_KEYS_JSON writer (src/input_context.cpp) and the driver drifting
apart. This test plays a short game through the driver's command line and checks the dump
protocol, an accepted action, an ignored key and the message log copy.

    python3 tools/playtest/test_cdda_tmux_integration.py

Needs tmux and a curses build (make TILES=0 cataclysm). Without them it skips, saying why.
Environment:
    CDDA_PLAYTEST_BINARY     the game binary (default: ./cataclysm at the repository root)
    CDDA_PLAYTEST_REQUIRED=1 fail instead of skipping (set in CI)
    CDDA_PLAYTEST_ARTIFACTS  directory to copy diagnostics into when the test fails
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from typing import Callable, List, Optional

REPO_ROOT = Path(__file__).resolve().parents[2]
DRIVER = REPO_ROOT / "tools" / "playtest" / "cdda_tmux.py"
SESSION = "itest"
HANDLED, IGNORED = 0, 4
LOGFMT_LINE = re.compile(
    r'turn=(?P<turn>-?\d+) ago="(?P<ago>(?:[^"\\]|\\.)*)" type=(?P<type>[a-z_]+) '
    r'message="(?P<message>(?:[^"\\]|\\.)*)"')
# Map actions that take a turn in place, tried in this order: no movement, so nothing in
# the random start (walls, furniture, monsters) can turn the key into another action.
MAP_ACTIONS = ["pause", "wait"]
LOAD_TIMEOUT = "240"


def binary_path() -> Path:
    return Path(os.environ.get("CDDA_PLAYTEST_BINARY", REPO_ROOT / "cataclysm")).resolve()


def missing_requirement() -> Optional[str]:
    if shutil.which("tmux") is None:
        return "tmux is not installed"
    if not binary_path().is_file():
        return f"no curses binary at {binary_path()} (build it with make TILES=0 cataclysm)"
    return None


class CursesPlaytestIntegration(unittest.TestCase):
    def setUp(self) -> None:
        reason = missing_requirement()
        if reason is not None:
            if os.environ.get("CDDA_PLAYTEST_REQUIRED") == "1":
                self.fail(f"CDDA_PLAYTEST_REQUIRED=1 but {reason}")
            self.skipTest(f"real-binary playtest skipped: {reason}")
        self.tmp = Path(tempfile.mkdtemp(prefix="cdda-itest-"))
        # TMPDIR moves the driver's state dir and TMUX_TMPDIR its tmux socket into our own
        # temporary directory, so the test cannot touch any other playtest or tmux server.
        self.env = dict(os.environ, TMPDIR=str(self.tmp), TMUX_TMPDIR=str(self.tmp),
                        LANG="C.UTF-8", LC_ALL="C.UTF-8")
        self.env.pop("TMUX", None)
        self.transcript: List[str] = []
        self.addCleanup(self.cleanup)

    def cleanup(self) -> None:
        subprocess.run(["tmux", "-L", "cdda-playtest", "kill-server"], env=self.env,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        shutil.rmtree(self.tmp, ignore_errors=True)

    # Driver and dump helpers

    def driver(self, *args: str, expect: int = HANDLED) -> subprocess.CompletedProcess:
        command = [sys.executable, str(DRIVER), "--session", SESSION, *args]
        result = subprocess.run(command, env=self.env, cwd=REPO_ROOT, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=600)
        self.transcript.append(f"$ cdda_tmux.py {' '.join(args)}  -> exit {result.returncode}\n"
                               f"{result.stderr}")
        self.assertEqual(result.returncode, expect,
                         f"cdda_tmux.py {' '.join(args)} exited {result.returncode}, "
                         f"expected {expect}:\n{result.stderr}")
        return result

    def run_dir(self) -> Path:
        pointer = self.tmp / "cdda-playtest" / SESSION / "current"
        return Path(pointer.read_text(encoding="utf-8").strip())

    def dump(self) -> dict:
        with open(self.run_dir() / "keys.json", encoding="utf-8") as stream:
            return json.load(stream)

    def wait_until(self, predicate: Callable[[dict], bool], what: str,
                   timeout: float = 30.0) -> dict:
        """Poll the dump until predicate holds; the deadline is the only use of time."""
        deadline = time.monotonic() + timeout
        last: dict = {}
        while time.monotonic() < deadline:
            try:
                last = self.dump()
            except (OSError, ValueError):
                last = {}
            if last and predicate(last):
                return last
            time.sleep(0.05)
        self.fail(f"timed out waiting for {what}; last dump: {json.dumps(last)[:2000]}")

    def assert_dump_structure(self, data: dict) -> None:
        for field, kind in [("sequence", int), ("input_sequence", int), ("ignored_inputs", int),
                            ("last_category", str), ("last_action", str), ("category", str),
                            ("timeout_ms", int), ("any_input", bool), ("actions", list)]:
            self.assertIn(field, data)
            self.assertIsInstance(data[field], kind, field)
        self.assertGreaterEqual(data["sequence"], 1)
        self.assertGreaterEqual(data["sequence"], data["input_sequence"])
        self.assertTrue(data["actions"], "a prompt with no actions")
        ids = [action["id"] for action in data["actions"]]
        self.assertEqual(len(ids), len(set(ids)), "duplicate action ids")
        for action in data["actions"]:
            self.assertEqual(set(action), {"id", "name", "keys", "keycodes", "mouse"})
            self.assertIsInstance(action["name"], str)
            for field in ["keys", "keycodes", "mouse"]:
                self.assertIsInstance(action[field], list)
                for key in action[field]:
                    self.assertIsInstance(key, str)
                    self.assertTrue(key)

    def bound_keys(self, data: dict) -> set:
        return {key for action in data["actions"] for key in action["keys"] + action["keycodes"]}

    def act(self, action_id: str, category: str) -> dict:
        """Run an action through the driver; check the dump records it and only it."""
        before = self.dump()
        self.assertIn(action_id, [action["id"] for action in before["actions"]],
                      f"{action_id} is not registered in {before['category']}")
        self.driver("act", action_id, "--quiet")
        after = self.dump()
        self.assertEqual(after["input_sequence"], before["input_sequence"] + 1)
        self.assertEqual(after["last_action"], action_id)
        self.assertEqual(after["last_category"], category)
        self.assertEqual(after["ignored_inputs"], before["ignored_inputs"])
        self.assertGreater(after["sequence"], before["sequence"])
        self.assert_dump_structure(after)
        return after

    # The test

    def test_play_now_action_ignored_key_and_message_copy(self) -> None:
        try:
            self.play()
        except BaseException:
            self.save_diagnostics()
            raise

    def play(self) -> None:
        self.driver("start", "--binary", str(binary_path()), "--seed", "integration",
                    "--size", "120x40", "--timeout", LOAD_TIMEOUT, "--quiet")
        menu = self.dump()
        self.assert_dump_structure(menu)
        self.assertEqual(menu["category"], "MAIN_MENU")
        self.assertEqual(menu["timeout_ms"], -1)
        self.assertEqual(menu["input_sequence"], 0)
        self.assertEqual(menu["ignored_inputs"], 0)
        self.assertEqual(menu["last_action"], "")

        # Play Now (default scenario). The main menu takes its hotkeys through ANY_INPUT, so
        # this needs the raw key; it is the hotkey the curses-playtest skill documents.
        self.driver("send", "d", "--timeout", LOAD_TIMEOUT, "--quiet")
        game = self.wait_until(lambda data: data["category"] == "DEFAULTMODE",
                               "the map after Play Now", timeout=float(LOAD_TIMEOUT))
        self.assertEqual(game["last_category"], "MAIN_MENU")
        self.assert_dump_structure(game)
        # The map redraws on a timer, so prompts keep starting without input.
        self.assertGreaterEqual(game["timeout_ms"], 0)
        ticking = game["sequence"]
        self.wait_until(lambda data: data["sequence"] > ticking + 2, "timed map redraws")
        self.assertEqual(self.dump()["input_sequence"], game["input_sequence"])

        # An ordinary action that spends a turn.
        map_ids = [action["id"] for action in game["actions"]]
        action = next((name for name in MAP_ACTIONS if name in map_ids), None)
        self.assertIsNotNone(action, f"none of {MAP_ACTIONS} is a map action: {map_ids}")
        self.act(action, "DEFAULTMODE")

        # The message log: a blocking prompt with no catch-all, so an unbound key is ignored.
        log = self.act("messages", "DEFAULTMODE")
        self.assertEqual(log["category"], "MESSAGE_LOG")
        self.assertEqual(log["timeout_ms"], -1)
        self.assertFalse(log["any_input"])
        self.assertIn("COPY_MESSAGES", [entry["id"] for entry in log["actions"]])
        unbound = next(key for key in "xzXZ" if key not in self.bound_keys(log))
        self.driver("send", unbound, "--quiet", expect=IGNORED)
        ignored = self.dump()
        self.assertEqual(ignored["ignored_inputs"], log["ignored_inputs"] + 1)
        self.assertEqual(ignored["input_sequence"], log["input_sequence"])
        self.assertEqual(ignored["sequence"], log["sequence"])
        self.assertEqual(ignored["category"], "MESSAGE_LOG")

        # Copy the log, then check the file the game wrote.
        self.act("COPY_MESSAGES", "MESSAGE_LOG")
        log_file = self.run_dir() / "user" / "config" / "message_log.txt"
        self.assertTrue(log_file.is_file(), f"{log_file} was not written")
        lines = log_file.read_text(encoding="utf-8").splitlines()
        self.assertTrue(lines, "message_log.txt is empty")
        turns = []
        for line in lines:
            match = LOGFMT_LINE.fullmatch(line)
            self.assertIsNotNone(match, f"not a logfmt message line: {line!r}")
            self.assertTrue(match.group("ago"))
            self.assertTrue(match.group("message"))
            turns.append(int(match.group("turn")))
        self.assertEqual(turns, sorted(turns), "messages are not oldest first")

        # Close the pop-up and the log, back to the map.
        popup = self.dump()
        quit_popup = "QUIT" if "QUIT" in [entry["id"] for entry in popup["actions"]] else None
        if quit_popup:
            self.act("QUIT", popup["category"])
        else:
            self.driver("send", "Escape", "--quiet")
        self.wait_until(lambda data: data["category"] == "MESSAGE_LOG", "the log after the pop-up")
        self.act("QUIT", "MESSAGE_LOG")
        self.wait_until(lambda data: data["category"] == "DEFAULTMODE", "the map after the log")

        self.driver("stop")
        alive = subprocess.run(["tmux", "-L", "cdda-playtest", "has-session", "-t", f"={SESSION}"],
                               env=self.env, stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL, check=False)
        self.assertNotEqual(alive.returncode, 0, "the session survived stop")

    # Diagnostics

    def save_diagnostics(self) -> None:
        sections = [("driver transcript", "\n".join(self.transcript))]
        screen = subprocess.run([sys.executable, str(DRIVER), "--session", SESSION, "screen"],
                                env=self.env, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, check=False)
        sections.append(("final screen", screen.stdout))
        try:
            run = self.run_dir()
        except OSError:
            run = None
        if run is not None:
            sections.append(("run dir", str(run)))
            for name in ["keys.json", "user/config/message_log.txt", "user/config/debug.log"]:
                path = run / name
                if path.is_file():
                    sections.append((name, path.read_text(encoding="utf-8", errors="replace")))
        report = "".join(f"\n===== {title} =====\n{body}\n" for title, body in sections)
        sys.stderr.write(f"\n[tmux session {SESSION} on socket cdda-playtest in {self.tmp}]"
                         f"{report}")
        artifacts = os.environ.get("CDDA_PLAYTEST_ARTIFACTS")
        if artifacts:
            target = Path(artifacts)
            target.mkdir(parents=True, exist_ok=True)
            (target / "playtest-report.txt").write_text(report, encoding="utf-8")
            if run is not None and run.is_dir():
                shutil.copytree(run, target / "run", dirs_exist_ok=True,
                                ignore=shutil.ignore_patterns("save", "*.zzip"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
