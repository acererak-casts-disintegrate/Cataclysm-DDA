---
name: test-quality
description: Write or review Cataclysm-DDA 0.I-custom Catch2 tests so they are deterministic, isolated from other tests, and clean up global state. Use when adding, changing or debugging tests, or fixing a flaky or order-dependent test.
---

# Test Quality (`0.I-custom`)

Adapted for DDA's test helpers from Cataclysm: Bright Nights' `test-quality` skill at [`c61c38b`](https://github.com/cataclysmbn/Cataclysm-BN/blob/c61c38b86b08f11b6391df1397591accb4f5bf5a/.agents/skills/test-quality/SKILL.md) (scarf005, CC-BY-SA 3.0).

## Gates

- Test one behaviour contract, not incidental implementation details.
- Use fixtures from `data/mods/TEST_DATA` for data whose values are random, balance-tuned or likely to change. Do not assert on base-game balance numbers unless the balance is the thing under test.
- Avoid assertions that depend on probability, wall-clock time, locale, file or directory order, memory-address order, or the current global options, unless the test pins them.
- Reproduce a reported flake with the failing `--rng-seed` before accepting a fix.
- Prefer deterministic fixtures or exact invariants to statistical assertions. Where a test must sample, size the margin so a failure is vanishingly rare, check it across many seeds, and pin `--rng-seed` in any reproduction. One passing seed proves nothing.
- Run new or changed tests with `-w NoTests` so a mistyped tag or name fails instead of matching nothing and exiting 0.
- CI runs each group in `--order lex` with a shared `--user-dir`. A test that passes alone can fail after another test leaves state behind. Before pushing a fix to a test that touches global state, run the focused test and then the CI-equivalent group command from the `build-and-test` skill.
- Any `debugmsg` logged during a run makes `cata_test` exit 1, even when every assertion passes (`tests/test_main.cpp`). When a test deliberately triggers an error, wrap only that call in `capture_debugmsg_during` (`src/debug.h`) and assert on the returned text. Never suppress or reset the global error flag.
- Use a fresh `--user-dir` for each local run (`--user-dir="$(mktemp -d)"`). Without one, `cata_test` reuses `./test_user_dir/`, carrying over past achievements and saves, which fails `achievements_tracker` and similar tests.

## Cleanup

- Restore any global you change with `restore_on_out_of_scope` (`src/cata_scope_helpers.h`). Use `override_option` and `scoped_weather_override` (`tests/options_helpers.h`) for options and weather.
- Call `clear_map()` and place the player explicitly with `setpos` when map contents or position matter. Call `clear_avatar()` (`tests/player_helpers.h`) before tests that depend on the avatar's state.
- `clear_avatar()` releases grabs, so a grab left by a failing `REQUIRE` does not reach the next test that calls it. A test that does not call `clear_avatar()` and calls `avatar::grab` must still release it with `grab( object_type::NONE )`.
- Do not leave creatures, NPCs, items, vehicles, worlds, temp files, calendar changes or option changes behind for later tests.
- Prefer adding a `TEST_DATA` fixture to changing base-game data inside a test body.

## Review checklist

- Does the test fail without the fix it accompanies? Revert the fix locally once to confirm.
- Does it pass with `--rng-seed time` several times, and with the CI order?
- Is every `REQUIRE` a real precondition? Use `CHECK` for the outcomes under test so one failure does not hide the others.
