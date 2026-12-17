---
name: build-and-test
description: Build Cataclysm-DDA (0.I-custom), run targeted or CI-mirroring Catch2 test suites across core and in-repo mods, and run pre-commit C++/JSON validators. Use when compiling, testing, or verifying changes before a PR.
---

# Build & Test (`0.I-custom`)

## 1. Check existing build artifacts first

Before compiling from scratch, check whether a build tree (`build/`, `obj/`, `tests/cata_test`) or `ccache` cache already exists in the environment (`ccache --show-stats`).

## 1a. Keep build and test output bounded

Claude Code runs `.claude/hooks/filter-build-output.py` before Bash commands, but Claude Code Projects cloud threads do not run repository hooks, and other agent tools may not either. Where the hook does not run, wrap verbose commands yourself (Linux, macOS, WSL or Git Bash):
```bash
.claude/hooks/run-filtered.sh 'make -j"$(nproc)" tests RELEASE=1 TILES=0 SOUND=0 LOCALIZE=0 CCACHE=1'
.claude/hooks/run-filtered.sh './tests/cata_test -w NoTests --user-dir="$(mktemp -d)" "[tag]"'
```
It saves the full log under `/tmp/` and prints only a bounded tail, keeping the exit status. On native Windows shells, redirect to a log file and read only the failures.

## 2. Building the test binary

### Fast Linux curses build (matches CI `Basic Build and Test`, without localization overhead)
```bash
make -j"$(nproc)" tests RELEASE=1 TILES=0 SOUND=0 LOCALIZE=0 CCACHE=1
```
Add `PCH=1` for faster repeated incremental rebuilds if supported by the compiler.

### CMake build (also generates `compile_commands.json` for `clangd` LSP)
```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DTILES=0 -DSOUND=0 -DLOCALIZE=0 -DTESTS=ON
cmake --build build -j"$(nproc)" --target cata_test
```
*(Symlink or copy `build/compile_commands.json` to repo root if using `clangd`; `compile_commands.json` is gitignored.)*

## 3. Running tests (iterate small, widen at the end)

### Targeted iteration
```bash
./tests/cata_test -w NoTests --user-dir="$(mktemp -d)" "[tag]"
./tests/cata_test -w NoTests --user-dir="$(mktemp -d)" "exact_test_case_name"
./tests/cata_test -w NoTests --user-dir="$(mktemp -d)" --mods=aftershock "[tag]"
./tests/cata_test -w NoTests --user-dir="$(mktemp -d)" --rng-seed 123456 "[tag]"
```
Always start with the narrowest tag or test name relevant to your edit.

Always pass `-w NoTests` to a filtered run. Without it, the bundled Catch2 2.13 exits 0 when the filter matches no test (`tests/catch/catch.hpp`, `Session::runInternal`), so a mistyped tag or name looks like a pass. Give each run a fresh `--user-dir`: without one, `cata_test` reuses `./test_user_dir/`, and leftover achievements or saves from earlier runs can fail later tests (for example `achievements_tracker`).

Run tests under a UTF-8 locale. A container whose `LANG` is unset (the C locale) aborts `W_NO_PADDING_widget_flag` and later widget tests in `utf8_to_wstr`; set `LANG=C.UTF-8` (or another UTF-8 locale from `locale -a`) first.

### Full CI-mirroring matrix (from `.github/workflows/matrix.yml` and `build-scripts/gha_test_only.sh`)

Each test group uses two Catch2 filter passes:
1. Slow pass: `"[slow] ~starting_items"`
2. Fast pass: `"~[slow] ~[.],starting_items"`

Standard CI flags:
```bash
--min-duration 20 --rng-seed time --order lex --user-dir=/tmp/cata_test_dir
```
CI starts each job from a clean runner, so its fixed `--user-dir` is fresh there. Locally, use `--user-dir="$(mktemp -d)"` instead, and add `-w NoTests`.

CI runs core plus **8 mod sets** (note that mod IDs differ from folder names for `Cata++` and `3d_printing`):

| CI Job | `--mods=` value | Folder in `data/mods/` |
| --- | --- | --- |
| Core | *(omit `--mods`)* | `data/json/` |
| Magiclysm | `magiclysm` | `Magiclysm` |
| Aftershock | `aftershock` | `Aftershock` |
| Xedra Evolved | `xedra_evolved` | `Xedra_Evolved` |
| Mind Over Matter | `mindovermatter` | `MindOverMatter` |
| Bionic Professions | `package_bionic_professions` | `package_bionic_professions` |
| Cataclysm++ | `Cata++` | `Cataclysm++` |
| Arcana | `Arcana` | `Arcana` |
| 3D Printing | `3d_printing,aftershock` | `3D_Printing` + `Aftershock` |

### All-mods load check (`[force_load_game]`)
Verifies every compatible mod combination loads cleanly (run whenever touching JSON, mods, or data loading):
```bash
./build-scripts/get_all_mods.py | while read -r mods; do
  ./tests/cata_test -w NoTests '[force_load_game]' --user-dir="$(mktemp -d)" --mods="$mods"
done
```

## 4. Pre-commit style & data checks

Run only the checks matching the files you modified:

- **C++ formatting (`.github/workflows/astyle.yml`):**
  ```bash
  make astyle-diff          # formats modified C++ files in place
  make astyle-check         # fails if any file violates .astylerc
  ```
- **JSON syntax & formatting (`.github/workflows/json.yml` & `gha_compile_only.sh`):**
  ```bash
  python3 build-scripts/validate_json.py
  tools/format/json_formatter.cgi <changed.json ...>   # build first via: make tools/format/json_formatter.cgi RELEASE=1
  ```
- **Additional JSON validators (when touching NPC dialogue, guns, or Generic Guns):**
  ```bash
  tools/dialogue_validator.py data/json/npcs/* data/json/npcs/*/* data/json/npcs/*/*/*
  tools/json_tools/generic_guns_validator.py
  tools/json_tools/gun_variant_validator.py -v -cin data/json
  ```

## 5. Known pre-existing intermittent flakes

If one of these fails on an unrelated change during a full suite run, rerun that single test once with `--rng-seed time` to confirm before spending time debugging it:
- `competent_shooter_accuracy` (`tests/ranged_balance_test.cpp`) — statistical hit-rate margin flake on rare RNG seeds.
- `uncraft_from_a_damaged_item` (`tests/uncraft_test.cpp`) — statistical yield margin flake on rare RNG seeds.
