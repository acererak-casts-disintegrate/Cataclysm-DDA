#!/usr/bin/env python3
"""Unit tests for cdda_tmux.py, with tmux and the game replaced by fakes.

Run with: python3 tools/playtest/test_cdda_tmux.py
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from typing import List
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cdda_tmux  # noqa: E402


def prompt(sequence: int, accepted: int = 0, ignored: int = 0, timeout_ms: int = 125) -> dict:
    return {"sequence": sequence, "input_sequence": accepted, "ignored_inputs": ignored,
            "last_category": "", "last_action": "", "category": "DEFAULTMODE",
            "timeout_ms": timeout_ms, "any_input": False, "actions": []}


class StateRootTest(unittest.TestCase):
    """Runs each test with STATE_ROOT inside a fresh temporary directory."""

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        patcher = mock.patch.object(cdda_tmux, "STATE_ROOT", Path(self.tmp.name) / "state")
        patcher.start()
        self.addCleanup(patcher.stop)


class SessionNameTest(StateRootTest):
    def test_accepts_plain_names(self) -> None:
        for name in ["cdda", "a", "run-2_b", "A" * 32]:
            self.assertEqual(cdda_tmux.check_session_name(name), name)

    def test_rejects_paths_and_odd_names(self) -> None:
        for name in ["", "..", "../home", "/etc", "a/b", "a b", "-x", ".hidden", "A" * 33,
                     "x\n", "=x", "a:b"]:
            with self.assertRaises(cdda_tmux.UsageError, msg=repr(name)):
                cdda_tmux.check_session_name(name)

    def test_session_dir_is_inside_state_root(self) -> None:
        directory = cdda_tmux.session_dir("cdda")
        self.assertEqual(directory.parent, cdda_tmux.STATE_ROOT)
        with self.assertRaises(cdda_tmux.UsageError):
            cdda_tmux.session_dir("../outside")

    def test_main_rejects_bad_session_before_any_command(self) -> None:
        with mock.patch.object(cdda_tmux, "tmux") as tmux, mock.patch("sys.stderr"):
            self.assertEqual(cdda_tmux.main(["--session", "../x", "stop"]), cdda_tmux.USAGE)
        tmux.assert_not_called()

    @unittest.skipUnless(hasattr(os, "symlink"), "needs symlinks")
    def test_refuses_symlinked_state_root(self) -> None:
        target = Path(self.tmp.name) / "elsewhere"
        target.mkdir()
        os.symlink(target, cdda_tmux.STATE_ROOT)
        with self.assertRaises(cdda_tmux.UsageError):
            cdda_tmux.state_root()


class StartTest(StateRootTest):
    def start_args(self, **overrides: object) -> argparse.Namespace:
        binary = Path(self.tmp.name) / "cataclysm"
        binary.write_text("", encoding="utf-8")
        values = dict(session="cdda", binary=str(binary), userdir=None, reuse_userdir=False,
                      lang="en", seed=None, size="80x24", timeout=1.0, quiet=True, game_args=[])
        values.update(overrides)
        return argparse.Namespace(**values)

    def run_start(self, args: argparse.Namespace) -> List[List[str]]:
        calls: List[List[str]] = []

        def fake_tmux(*tmux_args: str, **_: object) -> subprocess.CompletedProcess:
            calls.append(list(tmux_args))
            return subprocess.CompletedProcess(tmux_args, 1, stdout="")

        with mock.patch.object(cdda_tmux, "tmux", side_effect=fake_tmux), \
                mock.patch.object(cdda_tmux.shutil, "which", return_value="/usr/bin/tmux"), \
                mock.patch.object(cdda_tmux, "wait_for_first_prompt",
                                  return_value=cdda_tmux.HANDLED), \
                mock.patch.object(cdda_tmux, "report", return_value=cdda_tmux.HANDLED), \
                mock.patch("sys.stderr"):
            cdda_tmux.cmd_start(args)
        return calls

    def test_restart_keeps_earlier_runs(self) -> None:
        self.run_start(self.start_args())
        first = cdda_tmux.run_dir("cdda")
        (first / "user" / "keep.txt").write_text("x", encoding="utf-8")
        self.run_start(self.start_args())
        second = cdda_tmux.run_dir("cdda")
        self.assertNotEqual(first, second)
        self.assertTrue((first / "user" / "keep.txt").exists())
        self.assertEqual(second.parent, cdda_tmux.session_dir("cdda"))

    def test_refuses_non_empty_userdir(self) -> None:
        userdir = Path(self.tmp.name) / "saves"
        userdir.mkdir()
        (userdir / "options.json").write_text("{}", encoding="utf-8")
        with self.assertRaises(cdda_tmux.UsageError):
            self.run_start(self.start_args(userdir=str(userdir)))
        self.assertTrue((userdir / "options.json").exists())
        calls = self.run_start(self.start_args(userdir=str(userdir), reuse_userdir=True))
        self.assertTrue(any(call[0] == "new-session" for call in calls))

    def test_fresh_userdir_gets_a_language(self) -> None:
        self.run_start(self.start_args())
        options = cdda_tmux.run_dir("cdda") / "user" / "config" / "options.json"
        self.assertEqual(json.loads(options.read_text(encoding="utf-8")),
                         [{"name": "USE_LANG", "value": "en"}])

    def test_existing_options_and_empty_lang_are_left_alone(self) -> None:
        userdir = Path(self.tmp.name) / "saves"
        (userdir / "config").mkdir(parents=True)
        options = userdir / "config" / "options.json"
        options.write_text("[]", encoding="utf-8")
        self.run_start(self.start_args(userdir=str(userdir), reuse_userdir=True))
        self.assertEqual(options.read_text(encoding="utf-8"), "[]")
        self.run_start(self.start_args(lang=""))
        self.assertFalse((cdda_tmux.run_dir("cdda") / "user" / "config").exists())

    def test_game_gets_keys_file_and_no_blinking(self) -> None:
        calls = self.run_start(self.start_args(seed="abc"))
        new_session = next(call for call in calls if call[0] == "new-session")
        keys = cdda_tmux.run_dir("cdda") / "keys.json"
        self.assertIn(f"CATA_AVAILABLE_KEYS_JSON={keys}", new_session)
        self.assertIn("--no-blinking", new_session)
        self.assertEqual(new_session[new_session.index("--seed") + 1], "abc")

    def test_run_pointer_outside_session_is_refused(self) -> None:
        directory = cdda_tmux.session_dir("cdda")
        directory.mkdir(parents=True)
        (directory / "current").write_text(f"{self.tmp.name}\n", encoding="utf-8")
        with self.assertRaises(cdda_tmux.UsageError):
            cdda_tmux.run_dir("cdda")


class TmuxSocketTest(unittest.TestCase):
    def test_every_call_uses_own_socket(self) -> None:
        with mock.patch.object(cdda_tmux.subprocess, "run") as run:
            cdda_tmux.tmux("kill-session", "-t", "=cdda", check=False)
        command = run.call_args[0][0]
        self.assertEqual(command[:3], ["tmux", "-L", cdda_tmux.TMUX_SOCKET])

    def test_stop_targets_exact_session(self) -> None:
        with tempfile.TemporaryDirectory() as tmp, \
                mock.patch.object(cdda_tmux, "STATE_ROOT", Path(tmp) / "state"), \
                mock.patch.object(cdda_tmux, "tmux") as tmux, mock.patch("sys.stderr"):
            cdda_tmux.cmd_stop(argparse.Namespace(session="cdda"))
        tmux.assert_called_once_with("kill-session", "-t", "=cdda", check=False)


class WaitForKeyTest(unittest.TestCase):
    def wait(self, dumps: List[dict], before: dict, alive: bool = True) -> int:
        stream = iter(dumps)
        last = [before]

        def fake_read(_: str) -> dict:
            last[0] = next(stream, last[0])
            return last[0]

        with mock.patch.object(cdda_tmux, "read_keys", side_effect=fake_read), \
                mock.patch.object(cdda_tmux, "session_alive", return_value=alive), \
                mock.patch.object(cdda_tmux.time, "sleep"):
            return cdda_tmux.wait_for_key("cdda", before, timeout=0.2)

    def test_redraw_timeouts_are_not_acknowledgement(self) -> None:
        # The main map starts a new wait every 125 ms; none of them accepted the key.
        dumps = [prompt(sequence) for sequence in range(11, 200)]
        self.assertEqual(self.wait(dumps, prompt(10)), cdda_tmux.TIMED_OUT)

    def test_accepted_input_is_acknowledged(self) -> None:
        dumps = [prompt(11), prompt(12), prompt(13, accepted=1)]
        self.assertEqual(self.wait(dumps, prompt(10)), cdda_tmux.HANDLED)

    def test_ignored_key_is_reported(self) -> None:
        dumps = [prompt(11), prompt(11, ignored=1)]
        self.assertEqual(self.wait(dumps, prompt(10)), cdda_tmux.IGNORED)

    def test_blocking_prompt_needs_accepted_input_too(self) -> None:
        dumps = [prompt(11, timeout_ms=-1)]
        self.assertEqual(self.wait(dumps, prompt(10, timeout_ms=-1)), cdda_tmux.TIMED_OUT)

    def test_exit_is_reported(self) -> None:
        self.assertEqual(self.wait([], prompt(10), alive=False), cdda_tmux.EXITED)

    def test_old_binary_is_refused(self) -> None:
        old = {"sequence": 3, "category": "MAIN_MENU", "timeout_ms": -1}
        with self.assertRaises(cdda_tmux.UsageError):
            self.wait([], old)


class KeyNameTest(unittest.TestCase):
    def test_maps_game_key_names_to_tmux(self) -> None:
        cases = {"RETURN": "Enter", "ESC": "Escape", "PPAGE": "PageUp", "UP": "Up", "F5": "F5",
                 "k": "k", "?": "?", "BACKTAB": "BTab"}
        for game_name, tmux_name in cases.items():
            self.assertEqual(cdda_tmux.tmux_key_for({"keys": [game_name]}), tmux_name)

    def test_skips_names_it_cannot_send(self) -> None:
        self.assertEqual(cdda_tmux.tmux_key_for({"keys": ["KEYPAD_8", "8"]}), "8")
        self.assertIsNone(cdda_tmux.tmux_key_for({"keys": ["KEYPAD_8"]}))
        self.assertIsNone(cdda_tmux.tmux_key_for({"keys": []}))


if __name__ == "__main__":
    unittest.main()
