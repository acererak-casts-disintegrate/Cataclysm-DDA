#!/usr/bin/env python3
"""Tests for .agents/sync_skills.py. Run: python3 .agents/test_sync_skills.py"""

import io
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import sync_skills  # noqa: E402

SKILL = """---
name: {name}
description: {description}
---

# Body that only the canonical copy carries
"""


class SyncSkillsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.tmp.name)
        self.add_canonical("alpha", "First skill.")

    def tearDown(self):
        self.tmp.cleanup()

    def add_canonical(self, name, description):
        path = self.root / ".agents" / "skills" / name / "SKILL.md"
        path.parent.mkdir(parents=True, exist_ok=True)
        sync_skills.write_text(path, SKILL.format(name=name,
                                                  description=description))

    def stub(self, name):
        return self.root / ".claude" / "skills" / name / "SKILL.md"

    def run_sync(self, check):
        out, err = io.StringIO(), io.StringIO()
        code = sync_skills.sync(self.root, check, out=out, err=err)
        return code, out.getvalue(), err.getvalue()

    def test_missing_stub_fails_check_then_is_written(self):
        code, _, err = self.run_sync(check=True)
        self.assertEqual(code, 1)
        self.assertIn(".claude/skills/alpha/SKILL.md: missing or stale", err)
        self.assertFalse(self.stub("alpha").exists())

        code, out, _ = self.run_sync(check=False)
        self.assertEqual(code, 0)
        self.assertIn("wrote .claude/skills/alpha/SKILL.md", out)
        text = sync_skills.read_text(self.stub("alpha"))
        self.assertIn("description: First skill.", text)
        self.assertIn(".agents/skills/alpha/SKILL.md", text)
        self.assertNotIn("Body that only the canonical copy carries", text)
        self.assertEqual(self.run_sync(check=True)[0], 0)

    def test_stale_description_fails_check(self):
        self.run_sync(check=False)
        self.add_canonical("alpha", "Changed description.")
        code, _, err = self.run_sync(check=True)
        self.assertEqual(code, 1)
        self.assertIn("missing or stale", err)
        self.assertEqual(self.run_sync(check=False)[0], 0)
        self.assertIn("Changed description.",
                      sync_skills.read_text(self.stub("alpha")))

    def test_orphaned_stub_fails_check_then_is_removed(self):
        self.add_canonical("beta", "Second skill.")
        self.run_sync(check=False)
        (self.root / ".agents" / "skills" / "beta" / "SKILL.md").unlink()
        code, _, err = self.run_sync(check=True)
        self.assertEqual(code, 1)
        self.assertIn(".claude/skills/beta/SKILL.md: orphaned stub", err)

        code, out, _ = self.run_sync(check=False)
        self.assertEqual(code, 0)
        self.assertIn("removed .claude/skills/beta/SKILL.md", out)
        self.assertFalse(self.stub("beta").parent.exists())

    def test_hand_written_skill_is_never_overwritten(self):
        hand_written = "---\nname: alpha\ndescription: Local.\n---\n\nMine.\n"
        self.stub("alpha").parent.mkdir(parents=True)
        sync_skills.write_text(self.stub("alpha"), hand_written)
        for check in (True, False):
            code, _, err = self.run_sync(check=check)
            self.assertEqual(code, 1)
            self.assertIn("hand-written skill shadows the canonical one", err)
        self.assertEqual(sync_skills.read_text(self.stub("alpha")),
                         hand_written)

    def test_hand_written_skill_without_canonical_is_left_alone(self):
        path = self.stub("claude-only")
        path.parent.mkdir(parents=True)
        sync_skills.write_text(path, "---\nname: claude-only\n"
                                     "description: Local.\n---\n")
        self.run_sync(check=False)
        self.assertEqual(self.run_sync(check=True)[0], 0)
        self.assertTrue(path.exists())

    def test_frontmatter_without_description_is_rejected(self):
        path = self.root / ".agents" / "skills" / "bad" / "SKILL.md"
        path.parent.mkdir(parents=True)
        sync_skills.write_text(path, "---\nname: bad\n---\n")
        with self.assertRaises(ValueError):
            self.run_sync(check=True)


if __name__ == "__main__":
    unittest.main()
