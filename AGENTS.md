# Agent Instructions — Cataclysm-DDA (`0.I-custom`)

This repository is an **unofficial fork of Cataclysm: Dark Days Ahead 0.I-1** on branch `0.I-custom`.
Do not assume upstream `0.J`/experimental data formats or file upstream issues/PRs. See `CHANGES.md` for the full list of fork divergences.

## Repository Map

| Path | Contents |
| --- | --- |
| `src/` | Core C++17 engine (~665k LOC; several files exceed 8k–16k lines) |
| `tests/` | Catch2 test suite (`tests/cata_test`) |
| `data/json/` | Core game JSON (~48 MB) |
| `data/mods/` | In-repo mods (~49 MB); active fork mods: `Aftershock` (Earth setting, coilguns), `Cataclysm++`, `Arcana`, `3D_Printing` (plus `Magiclysm`, `MindOverMatter`, `Xedra_Evolved`, `package_bionic_professions`) |
| `lang/en_GB/` | British English generator (`spelling.tsv`, `vocabulary.tsv`, `keep.txt`, `make_en_GB_po.py`) |
| `tools/` | Formatters (`tools/format/json_formatter.cgi`) and JSON validators (`tools/json_tools/`, `tools/dialogue_validator.py`) |
| `build-scripts/` | CI scripts (`gha_compile_only.sh`, `gha_test_only.sh`, `validate_json.py`, `get_all_mods.py`) |
| `.github/workflows/` | CI matrix, `astyle.yml`, `json.yml`, `en_GB.yml`, `release.yml` |

## Context & Token Discipline (Read First)

This repo is huge; uncontrolled searches and unfiltered logs burn enormous token budgets.

1. **Never search or read checked-in bulk directories:**
   - `lang/po/` (695 MB of `.po` translations — never grep or read; `lang/po/en_GB.po` is regenerated via `lang/update_en_GB.sh`, never hand-edited)
   - `src/third-party/` (vendored ImGui, FlatBuffers, zstd, etc.)
   - `gfx/` (tilesets/sprites) and `doxygen_doc/`
   - Build output directories (`build/`, `obj/`, `tests/obj/`)
2. **Always scope searches** to narrow paths (`src/`, `tests/`, `data/json/items/`, or a specific `data/mods/<Mod>/`).
3. **Never read mega-files in full** (`src/item.cpp`, `src/game.cpp`, `src/character.cpp`, `src/map.cpp`, `src/activity_actor.cpp`, `src/iuse.cpp`, `src/npctalk.cpp`, `src/vehicle.cpp`). Locate symbols with targeted grep or `clangd` LSP first, then read only the needed line range.
4. **Delegate bulk exploration, grunt work, and full test runs to faster/cheaper subagents** so verbose output stays out of the main conversation and flagship reasoning models aren't burned on mechanical steps:
   - **Claude Code:** delegate to `codebase-explorer` (Haiku) and `test-runner` (Sonnet) under `.claude/agents/`; reserve Opus/Fable for complex C++ architecture or tricky debugging.
     - **Claude Code with non-Anthropic models** (`ANTHROPIC_BASE_URL` pointed at a local or third-party endpoint): requests always go to your endpoint, but `.claude/settings.json` and `.claude/agents/*.md` request the aliases `sonnet` and `haiku`. Either map each alias to a model your endpoint serves, or run every subagent on your main model. Put the choice in `.claude/settings.local.json` (git-ignored; it overrides the shared settings):
       ```json
       { "env": { "ANTHROPIC_DEFAULT_SONNET_MODEL": "<your model>", "ANTHROPIC_DEFAULT_HAIKU_MODEL": "<your model>", "ANTHROPIC_DEFAULT_OPUS_MODEL": "<your model>" } }
       ```
       or, to ignore the agent pins and use the main model everywhere (`inherit` clears the shared `sonnet` value; with the force flag alone, every subagent would be forced onto `sonnet`):
       ```json
       { "env": { "CLAUDE_CODE_SUBAGENT_MODEL": "inherit", "CLAUDE_CODE_SUBAGENT_MODEL_FORCE": "1" } }
       ```
       Some background calls request a built-in Claude model name regardless, so your endpoint should accept or catch unknown model names.
   - **Google Antigravity (Gemini 4):** delegate searches, log triage, and routine test/build grunt work down a tier (`research` or `flash` / `flash_lite` subagents — e.g. Gemini 4 Neon delegating grunt work to Gemini 4 Hydrogen, or Gemini 4 Carbon delegating to Hydrogen or Neon).
   - **OpenAI Codex (GPT-6):** delegate searches, log triage, and routine test/build grunt work to lighter `explorer` / `worker` subagents (e.g. GPT-6 / 6.2 Astra delegating grunt work to GPT-6 Luna or GPT-6.1 / 6.2 Sol, or Sol delegating focused lookups to Luna); reserve Astra (and `Max` / `Ultra` effort) for complex C++ architecture or tricky debugging.
   - **Grok Build:** use targeted `explore` subagents for scoped lookups and avoid wide parallel subagent swarms on routine searches/builds (every child session draws from the same usage pool).
5. **Keep command output bounded.** Prefer targeted Catch2 test tags while iterating; redirect full build/test logs to `/tmp/` and inspect only failures.

## Skills

Task-specific instructions are Agent Skills in `.agents/skills/<name>/SKILL.md`, the shared copy for every tool. If your tool does not load skills automatically, read the matching file before starting that kind of task:

| Skill | Path | Load when |
| --- | --- | --- |
| `build-and-test` | `.agents/skills/build-and-test/SKILL.md` | Compiling, running Catch2 tests, CI-mirroring suites, pre-commit validators |
| `cdda-json` | `.agents/skills/cdda-json/SKILL.md` | Editing anything under `data/json/` or `data/mods/` |
| `curses-playtest` | `.agents/skills/curses-playtest/SKILL.md` | Checking a change in the running game: driving a curses build in tmux |
| `en-gb-localization` | `.agents/skills/en-gb-localization/SKILL.md` | Player-facing English text changed; British spelling rules |
| `test-quality` | `.agents/skills/test-quality/SKILL.md` | Writing, reviewing or de-flaking tests |

Codex, Antigravity and other Agent Skills tools read `.agents/skills/` directly. Claude Code reads only `.claude/skills/`, so `.claude/skills/<name>/SKILL.md` holds generated stubs that point to the shared copy. Edit only `.agents/skills/`, then run `python3 .agents/sync_skills.py` to refresh the stubs; CI runs it with `--check`. Plain-file stubs are used because Git on Windows does not check out symlinks by default.

`AGENTS.md` is the only instruction file. `CLAUDE.md` exists only to import it for Claude Code; put new instructions here, not in tool-specific files.

## Build & Test Workflow

Check for an existing build directory or `ccache` before compiling from scratch. For full CI-mirroring commands, mod sets, and known flakes, load the `build-and-test` skill (`.agents/skills/build-and-test/SKILL.md`).

- **Fast curses test build (Linux):**
  ```bash
  make -j"$(nproc)" tests RELEASE=1 TILES=0 SOUND=0 LOCALIZE=0 CCACHE=1
  ```
- **Targeted Catch2 iteration (always start here):**
  ```bash
  ./tests/cata_test -w NoTests --user-dir="$(mktemp -d)" "[tag]"
  ./tests/cata_test -w NoTests --user-dir="$(mktemp -d)" "exact_test_case_name"
  ./tests/cata_test -w NoTests --user-dir="$(mktemp -d)" --mods=aftershock "[tag]"
  ```
  `-w NoTests` makes a filter that matches nothing fail; without it Catch2 exits 0. A fresh `--user-dir` stops state from earlier runs (achievements, saves) leaking in; without one, `cata_test` reuses `./test_user_dir/`.
- **Bounded output where hooks do not run** (Claude Code Projects cloud threads, other tools): wrap verbose commands in `.claude/hooks/run-filtered.sh '<command>'`, which keeps the full log under `/tmp/` and prints a bounded tail.
- **Formatting & validation before committing:**
  - C++: `make astyle-diff` (or `astyle --options=.astylerc -n <files>`) and `make astyle-check`
  - JSON: `tools/format/json_formatter.cgi <files>` and `python3 build-scripts/validate_json.py`
  - Player-facing English text changed: regenerate British English with `lang/update_en_GB.sh` (see `en-gb-localization` skill)

## C++17 & Portability Rules

CI builds and tests on Linux (Clang/GCC), Windows (MSVC), macOS, and FreeBSD/OpenBSD/NetBSD:

- Cast `char` to `unsigned char` before `<cctype>` calls (`std::isspace`, `std::isdigit`, etc.) to avoid UB on UTF-8 bytes.
- Qualify math functions (`std::abs`, `std::sqrt`, `std::erf`, `std::erfc`).
- Bind range-`for` variables by `const auto &` for non-trivial types (avoid accidental container copies).
- Follow `.astylerc` formatting (4-space indent, spaces inside parens, etc.).

## Fork-Specific Content Guardrails

- **No natural portal storms** and **Exodii reduced to rare crashed-pod sites** — do not reintroduce Exodii bases/NPCs or portal-storm scenarios.
- **0.I data format** — do not copy `0.J`/experimental JSON fields without verifying `src/` parses them; check Generic Guns compatibility when adding ammo/guns (see `cdda-json` skill).
- Update `CHANGES.md` when adding user-visible features or notable fork changes.

## Git & Attribution

- Agents should work on a feature branch off `0.I-custom` (do not push directly to `0.I-custom` unless explicitly asked).
- Include `[skip ci]` in the commit message for changes that do not affect game code, tests, or game data (e.g., docs, `AGENTS.md`, `CHANGES.md`, `.claude/` / `.agents/` config) so CI runners are not spun up unnecessarily. Exception: omit it when a commit touches `.agents/` or `.claude/skills/`, so the lightweight skill-stub check (`agent-skills.yml`) runs; the build workflows already ignore those paths.
- **Link references to other repositories explicitly.** This repository is a GitHub fork of `CleverRaven/Cataclysm-DDA`, so GitHub resolves a bare `#123` in a PR body, commit message or comment to this fork's own issue or PR 123 if one exists and to CleverRaven's otherwise, whichever project the number came from. A bare `#123` is right only for this fork's own issues and PRs. For any other repository (upstream DDA, Cataclysm: Bright Nights, mod repositories, other forks) use a full URL or GitHub's cross-repository form, such as `CleverRaven/Cataclysm-DDA#70325`, `cataclysmbn/Cataclysm-BN#11154` or `cataclysmbn/Cataclysm-BN@4836a7c`. In Markdown files such as `CHANGES.md`, which GitHub does not autolink, write a full link. After posting, check that each link on the rendered page opens the intended PR, issue or commit.
- `Co-authored-by:` is fine for verified official AI accounts only:
  - Claude: `Co-authored-by: Claude <noreply@anthropic.com>`
  - Google Antigravity: `Co-authored-by: Antigravity <334007313+antigravity-for-github[bot]@users.noreply.github.com>`
  - OpenAI Codex: `Co-authored-by: Codex <noreply@openai.com>`
- **Never** invent or guess `@users.noreply.github.com` addresses for agents without an official GitHub account (e.g., never `grok@users.noreply.github.com` or `antigravity@users.noreply.github.com`); use plain text like `Assisted-by: <Agent>` with no email address instead.

## Compact instructions

When compacting conversation history, preserve:
- Modified file paths and a concise summary of each change and its rationale.
- Exact build flags, Catch2 test commands, RNG seeds, and pass/fail results.
- Open follow-ups (formatting, `CHANGES.md`, `lang/po/en_GB.po` regeneration, remaining test groups).
