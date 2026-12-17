---
name: curses-playtest
description: Play a curses build of Cataclysm-DDA (0.I-custom) in tmux to check a change in the running game, with machine-readable prompts and keys. Use when a change needs checking in play, not only in Catch2 tests.
---

# Curses playtest (`0.I-custom`)

Catch2 tests cover most changes. Use a playtest when the change is in a menu, a prompt, the map view or a flow across several screens, or when the person asks to see it working in game. Needs tmux, so it runs on Linux, macOS and WSL; native Windows agents need a WSL or cloud shell.

## 1. Build the curses binary

```bash
make -j"$(nproc)" cataclysm RELEASE=1 TILES=0 SOUND=0 LOCALIZE=0 CCACHE=1
```
The `tests` target does not build `./cataclysm`; name both targets to get both.

## 2. What the game provides

- **`CATA_AVAILABLE_KEYS_JSON=<file>`**: at every input prompt the game rewrites the file (atomically) with:
  - `sequence`: rises by one at every prompt, so a new value means the game has processed the last key and is waiting again;
  - `category`: the input context, such as `MAIN_MENU`, `DEFAULTMODE` (the main map), `UILIST`, `OVERMAP`, `MESSAGE_LOG`;
  - `timeout_ms`: `-1` when the prompt waits for a key. A positive value means the screen redraws on a timer (look around, construction, the map editor), so `sequence` rises without any key;
  - `any_input`: the prompt accepts any key (a text field, a "press any key" pop-up);
  - `actions`: every action the prompt accepts, with `id`, `name`, `keys` (characters), `keycodes` (with modifiers) and `mouse`.
- **`--no-blinking`**: no blinking text, and overmap overlays drawn steadily, so two captures of the same state match. The curses overmap then waits for a key instead of redrawing every blink.
- **Message log copy**: in the message log (`P`), `C` writes the messages that pass the filter to `<userdir>/config/message_log.txt` as logfmt lines (`turn=… ago="…" type=… message="…"`), oldest first.

## 3. The driver script

`tools/playtest/cdda_tmux.py` wraps tmux. Each command prints the screen on stdout and a status line on stderr (`[prompt N category=… timeout_ms=…]`). Exit status 2 is a timeout and 3 means the game exited.

```bash
tools/playtest/cdda_tmux.py start --seed playtest   # fresh user dir, waits for the main menu
tools/playtest/cdda_tmux.py actions                  # what this prompt accepts, and the keys
tools/playtest/cdda_tmux.py send n                   # one key, then wait for the next prompt
tools/playtest/cdda_tmux.py send Down Down Enter     # several keys, one prompt each
tools/playtest/cdda_tmux.py type "Test World"        # literal text into a text field
tools/playtest/cdda_tmux.py screen                   # print the screen again
tools/playtest/cdda_tmux.py stop
```
Key names are tmux's: a single character, `Enter`, `Escape`, `Up`, `Down`, `Left`, `Right`, `PageUp`, `PageDown`, `Tab`, `BSpace`, `F1`, `C-c`. Pass `--session NAME` before the command to run several games. Arguments after `--` on `start` go to the game. Files live in `$TMPDIR/cdda-playtest/<session>/` (`keys.json`, `user/`) and stay after `stop`.

Choose keys from `actions`, not from memory: bindings differ between contexts and the player may have remapped them.

## 4. Starting a game

With a fresh user dir the main menu opens on New Game. `d` (Play Now, default scenario) creates a world and a random character and goes straight to the map (`DEFAULTMODE`), with no world or character screens. Allow up to two minutes for it: pass `--timeout 120` to that `send`.

```bash
tools/playtest/cdda_tmux.py start --seed playtest --quiet
tools/playtest/cdda_tmux.py send d --timeout 120
```
For a set scenario, profession or mods, go through New Game's other entries or the World tab, reading `actions` and the screen at each step. To quit, press `S` on the map and answer `Y`: the save-and-quit prompt is case-sensitive, although `actions` also lists `y`. Then `q` and `Y` on the main menu, or just `stop`.

Things the main map does that a script must allow for:
- It redraws every 125 ms (`timeout_ms` 125), so `sequence` keeps rising while it waits. `send` allows for this: after a key sent to a timed prompt, it waits until a prompt that blocks, a prompt in another context, or the second new prompt. Pop-ups (`POPUP_WAIT`, `YESNO`) also redraw on a 50 ms timer.
- Weather animations change the map between captures; for a stable screen pick a clear-weather start or turn animations off in the options.
- Keys go to whichever prompt is open. After `Escape`, check the status line's category before the next key: one `Escape` too many lands on the map, where most letters start an action.

## 5. Reading the result

- The screen text from `send` or `screen` is the main evidence. Quote the lines that show the change.
- For message text, open the log with `P`, filter if needed, press `C`, then read `message_log.txt` from the user dir's `config/`.
- Saves are in `<userdir>/save/<world>/`. World data compression (`WORLD_COMPRESSION2`) is on by default; turn it off in the options before creating the world to read save files as plain JSON.
- `--seed` seeds the random number generator but does not make a run repeatable: two Play Now starts with the same seed gave different characters. Compare outcomes, not exact screens, across runs.

## 6. Clean up

Run `stop` when finished; a game left running holds a CPU core.
