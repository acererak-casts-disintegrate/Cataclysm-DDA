#!/usr/bin/env python3
"""PreToolUse Bash hook: wrap verbose CDDA build/test commands.

Compatible with both Claude Code (tool_input.command) and Grok Build
(toolInput.command). Commands that already pipe/redirect output or chain
multiple statements pass through untouched.
"""

import json
import os
import re
import shlex
import sys

# Optional leading VAR=val env assignments before the executable
ENV_PREFIX = r"(?:[A-Za-z_][A-Za-z0-9_]*=(?:'[^']*'|\"[^\"]*\"|\S+)\s+)*"

# Optional leading "cd <dir> && " for out-of-tree CMake/Ninja builds
CD_PREFIX = r"(?:cd\s+(?:'[^']*'|\"[^\"]*\"|[^\s;&|<>]+)\s+&&\s+)?"

VERBOSE_CMD_RE = re.compile(
    r"^\s*"
    + CD_PREFIX
    + ENV_PREFIX
    + r"(?:"
    r"make(?:\s|$)"
    r"|cmake\s+--build(?:\s|$)"
    r"|ninja(?:\s|$)"
    r"|(?:\./)?tests/cata_test(?:-tiles)?(?:\s|$)"
    r"|(?:bash\s+)?(?:\./)?build-scripts/gha_(?:compile|test)_only\.sh(?:\s|$)"
    r")"
)

SKIP_PATTERNS = (
    # Already piped, redirected, multi-line, or chained with ; / || / &
    re.compile(r"[\n\r|><;`]"),
    re.compile(r"(?:^|\s)&(?:\s|$)"),
    re.compile(r"run-filtered\.sh"),
    # Lightweight inspection flags that should pass through untouched
    re.compile(r"\bmake\b[^\n]*\s(?:-n|--dry-run|-v|--version|--help)\b"),
    re.compile(
        r"\bcata_test(?:-tiles)?\b[^\n]*\s"
        r"(?:--list-tests|--list-tags|-h|--help)\b"
    ),
)


def should_wrap(cmd: str) -> bool:
    if not cmd or not cmd.strip():
        return False
    # Allow at most one "&&" and only for a leading "cd <dir> && <cmd>"
    if "&&" in cmd:
        starts_with_cd = cmd.lstrip().startswith("cd ")
        if (
            cmd.count("&&") > 1
            or not starts_with_cd
            or not re.match(r"^\s*" + CD_PREFIX, cmd)
        ):
            return False
    for pat in SKIP_PATTERNS:
        if pat.search(cmd):
            return False
    return bool(VERBOSE_CMD_RE.match(cmd))


def main() -> int:
    raw = sys.stdin.read()
    if not raw.strip():
        return 0
    try:
        data = json.loads(raw)
    except json.JSONDecodeError:
        return 0

    tool_input = data.get("tool_input")
    if not isinstance(tool_input, dict):
        tool_input = data.get("toolInput")
    if not isinstance(tool_input, dict):
        return 0

    cmd = tool_input.get("command")
    if not isinstance(cmd, str) or not should_wrap(cmd):
        return 0

    hook_dir = os.path.dirname(os.path.abspath(__file__))
    runner = os.path.join(hook_dir, "run-filtered.sh")
    wrapped = f"bash {shlex.quote(runner)} {shlex.quote(cmd)}"

    updated = dict(tool_input)
    updated["command"] = wrapped
    out = {
        "hookSpecificOutput": {
            "hookEventName": "PreToolUse",
            "updatedInput": updated,
        }
    }
    sys.stdout.write(json.dumps(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
