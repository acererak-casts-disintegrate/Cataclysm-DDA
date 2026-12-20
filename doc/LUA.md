# Lua scripting for mods

This fork embeds Lua 5.4 beside effect_on_conditions (EoCs). Lua is for logic that EoCs express badly: ordered histories, tables of rules, ranking, state that ages. Effects that change the world stay in JSON EoCs, which a script runs. Keep simple transforms, dialogue and single checks in JSON.

Builds compile Lua in with `CATA_LUA=1`, the default. A `CATA_LUA=0` build has no Lua at all.

Current users: Mind Over Matter's Nether Attunement consequences, Noetic Feedback Shunt and Gateway destinations (`data/mods/MindOverMatter/lua/`; `gateway.lua` is the worked example of `ctx:menu`), Magiclysm's spell combinations (`data/mods/Magiclysm/lua/spell_combos.lua`) and Xedra Evolved's vampire feeding ledger (`data/mods/Xedra_Evolved/lua/feeding_ledger.lua`). They are working examples of everything below.

* [Loading scripts](#loading-scripts)
* [Calling Lua from JSON](#calling-lua-from-json)
* [The script environment](#the-script-environment)
* [`cata`](#cata)
* [Context: `ctx`](#context-ctx)
* [Talkers](#talkers)
* [Menus](#menus)
* [Values passed between Lua and EoCs](#values-passed-between-lua-and-eocs)
* [Events](#events)
* [Saved state: `cata.store`](#saved-state-catastore)
* [Translation](#translation)
* [Limits and errors](#limits-and-errors)
* [Testing](#testing)

## Loading scripts

A mod names its entry scripts in `modinfo.json` ([MODDING.md](MODDING.md)):

```json
"lua_scripts": [ "lua/main.lua" ],
"lua_optional": true
```

* Scripts run in the listed order when the mod's data loads, after its JSON. They run again whenever data reloads, in a fresh state.
* `require("name")` loads `lua/name.lua` from the same mod, once, and returns what it returns; `require("combat.rules")` loads `lua/combat/rules.lua`. Names are relative, without `..` or a file extension, and cannot leave the mod's `lua/` folder.
* `lua_optional` (default false) lets a `CATA_LUA=0` build load the mod without its scripts. Without it, such a build refuses the mod. A `lua_optional` mod must not call Lua from JSON unless it guards the call: Xedra Evolved's ledger sets a global from its `game_load` handler and checks it first (see `vampire_feeding_ledger.json`).
* Scripts load before a save is read, so they must not read saved state or the player at load time. Use the `game_load` and `game_start` events for that.

## Calling Lua from JSON

Scripts register named functions. JSON calls them in three ways.

| JSON | Calls | Lua receives | Lua returns |
| --- | --- | --- | --- |
| Effect `{ "run_lua": "mod.name", "args": { ... } }` | A handler from `cata.register_handler` | `ctx`, `args` | Optional table: each string key becomes a context variable (`_key` in EoC maths) |
| Condition `{ "lua": "mod.name", "args": { ... } }` | A query from `cata.register_query` | `ctx`, `args` | A truthy value for true |
| Maths `lua('mod.name', a, b)` | A query from `cata.register_query` | `ctx`, `a`, `b` | A number |

`args` values may be numbers, strings, arrays, or any value EoCs accept (`{ "context_val": "x" }`, `{ "u_val": "y" }`, maths), evaluated when the call runs. The long form `{ "run_lua": { "handler": "mod.name", "args": { ... } } }` works for effects and conditions.

At data load every name JSON uses is checked against the loaded scripts. Add `"late_bound": true` beside `handler` when the script registers the name later, for example from `cata.on_loaded`.

Name handlers and queries with the mod's prefix (`mom.`, `magiclysm.`, `xe.`). A name registered by two mods raises a debugmsg.

## The script environment

Each mod has its own global environment. Globals one mod sets are invisible to the others, and each mod has its own copies of `string`, `table`, `math` and `utf8`, so changing them affects only that mod.

Available: the Lua base library except `dofile`, `loadfile`, `load` and `collectgarbage`; `string`, `table`, `math` (without `random` and `randomseed`) and `utf8`; `require`; `print`, which writes to the debug log; `_` and `n_gettext` ([Translation](#translation)).

Not available: `io`, `os`, `debug`, `package`, `coroutine`. Randomness goes through `ctx:rng_int` and the other `ctx` functions, so it follows the game's random state.

## `cata`

| Function | Does |
| --- | --- |
| `cata.register_handler(name, fn)` | Registers an action for `run_lua`. `fn(ctx, args)`. |
| `cata.register_query(name, fn)` | Registers a read-only query for `lua` conditions and `lua()` maths. |
| `cata.register_service(name, value)` | Publishes a value, usually a table of functions, for other mods' scripts. |
| `cata.get_service(name)` | The value another mod registered under `name`, or `nil`. |
| `cata.on_loaded(fn)` | Runs `fn()` once every mod's scripts have loaded, in registration order. Use it to fetch services from mods later in the load order. |
| `cata.on_event(name, fn)` | Runs `fn(ctx, ev)` for every game event of that type ([Events](#events)). |
| `cata.turn()` | The current turn, as an integer count of turns since turn zero. |
| `cata.store` | This mod's saved table ([Saved state](#saved-state-catastore)). |
| `cata.log(message)` | Writes a line to the debug log. |

`on_loaded` and `on_event` work only while scripts load. `register_*` also works later, for example from an `on_loaded` function; JSON that names such a handler or query needs `"late_bound": true`.

## Context: `ctx`

Every handler, query and event handler receives a `ctx` for the dialogue it runs in. Queries get a read-only one: functions marked "action" raise an error in a query.

| Function | Does |
| --- | --- |
| `ctx:u()`, `ctx:npc()` | The alpha and beta talkers, or `nil`. |
| `ctx:has_alpha()`, `ctx:has_beta()` | Whether they exist. |
| `ctx:is_query()` | True in a query. |
| `ctx:get_context(key)` | A context variable (EoC `_key`), or `nil`. |
| `ctx:set_context(key, value)` | Action. Sets a context variable. |
| `ctx:get_global(key)` | A global variable, or `nil`. |
| `ctx:set_global(key, value)` | Action. Sets a global variable; `nil` removes it. |
| `ctx:test_eoc(id, vars)` | Whether the EoC's condition holds, with the optional `vars` added as context variables. |
| `ctx:run_eoc(id, vars)` | Action. Runs the EoC now in a copy of this dialogue, with `vars` added as context variables. Returns whether it ran, and a table of the context variables it left. |
| `ctx:queue_eoc(id, seconds, vars)` | Action. Queues the EoC on the alpha character after `seconds`. |
| `ctx:rng_int(lo, hi)`, `ctx:rng_float(lo, hi)`, `ctx:one_in(n)`, `ctx:x_in_y(x, y)` | Action. Random numbers from the game's generator; refused in queries, since a roll advances its state. |
| `ctx:menu(spec)` | Action. Shows the player a list to choose from and returns the chosen entry's index, or `nil` ([Menus](#menus)). |
| `ctx:add_msg(text, type)` | Action. Adds a message to the log when the alpha is the player. `type` is `good`, `bad`, `mixed`, `neutral`, `info` or `warning`; default `neutral`. |

## Talkers

Talkers are the characters, NPCs and monsters in a dialogue. A talker handle is valid only during the call that produced it; keeping one and using it later raises an error.

| Method | Returns |
| --- | --- |
| `t:id()` | The character id, the same number event fields give, or `nil` for a monster. |
| `t:pos()` | The absolute map position as `{ x, y, z }`. |
| `t:get_var(key)` | The talker's variable (EoC `u_key`), or `nil`. |
| `t:set_var(key, value)` | Action. Sets it; `nil` removes it. |
| `t:has_trait(id)`, `t:has_flag(id)`, `t:has_effect(id, bodypart)`, `t:has_bionic(id)` | Booleans. `bodypart` is optional; an unknown one raises an error. |
| `t:effect_intensity(id, bodypart)` | The effect's intensity, or -1 without it. `bodypart` is optional; an unknown one raises an error. |
| `t:vitamin(id)`, `t:skill(id)`, `t:spell_level(id)` | Integers. |
| `t:power_j()` | Bionic power in joules. |

## Menus

`ctx:menu(spec)` opens the same list picker as the EoC effect `run_eoc_selector`, built from data instead of a fixed list of EoCs:

```lua
local choice = ctx:menu{
    title = _("Choose a gateway."),
    entries = {
        { text = _("Home"), desc = _("The cabin by the lake."), key = "h" },
        { text = _("Laboratory"), disabled = _("Too far away to reach.") },
    },
    allow_cancel = true,
}
if choice == nil then
    return
end
```

* It returns the 1-based index of the chosen entry, or `nil` if the player cancels.
* Each entry needs `text`. `desc` is shown below the list while the entry is highlighted. `disabled` greys the entry out and adds its reason to the description; `nil`, `false` and `""` leave it enabled, so `disabled = too_far and _("Too far away.")` works. `key` is one ASCII letter or digit, used by no other entry; without it, or on a disabled entry, a key is assigned.
* `title` defaults to "Select an option.". `allow_cancel` is a boolean and defaults to true; a menu with no enabled entry must allow cancelling.
* At most 200 entries. A malformed spec raises an error.
* Only the player sees menus: with an NPC or monster as alpha, or no alpha, it returns `nil` at once. A script that NPCs also run must choose for them.
* It is refused in queries and conditions, and inside `cata.on_event()` handlers, including anything they run, so a menu never appears in the middle of a turn. Open menus from handlers that a player action starts: a spell, an activated item or mutation, a dialogue response.

Tests cannot show a screen. `cata_lua::set_menu_answers_for_test({ 2, 0 })` queues answers (an index, or 0 to cancel) that menus take in turn; while answers are active, a menu with none left raises an error, as does a cancel or disabled answer to a menu that cannot be cancelled. A menu opened in a test without queued answers raises an error. `cata_lua::last_menu_for_test()` returns the last menu as the script built it, and `clear_menu_answers_for_test()` ends the mode.

## Values passed between Lua and EoCs

| EoC value | Lua value |
| --- | --- |
| Number | Number |
| String | String |
| Array | Table with keys 1 to n |
| Location (`u_location_variable` and the like) | Table `{ x = ..., y = ..., z = ... }` of whole numbers, an absolute map position |
| Unset | `nil` |

Going the other way, a table whose only keys are `x`, `y` and `z`, all whole numbers, becomes a location, so `t:set_var("home", t:pos())` stores a location variable that EoCs can teleport to or measure with `distance()`. Booleans become 1 and 0. Any other table must be an array, or the call raises an error.

## Events

`cata.on_event(name, fn)` runs `fn(ctx, ev)` for each game event of that type. `name` is a type from the event table in [EFFECT_ON_CONDITION.md](JSON/EFFECT_ON_CONDITION.md#event-eoc-types), and an unknown name fails the script load.

* Handlers run after the JSON `EVENT` EoCs for the same event, with the alpha talker those EoCs get (the event's character, otherwise the player). `ctx:has_alpha()` is false when there is none.
* `ev` is read-only and holds the event's fields: ids and strings as strings, numbers and character ids as integers, positions as `{ x, y, z }`.
* An event whose only character is not a known character is skipped, as EVENT EoCs skip it.
* A handler that raises an error is reported once and disabled until data reloads.
* Events with no Lua handler never enter Lua.
* Tests run with every in-repo mod's handlers loaded in some CI job, so a test must not assume that no mod handles an event. Compare `cata_lua::has_event_handler()` against its value before the test registers its own.

## Saved state: `cata.store`

`cata.store` is a table saved in the player's save, under the member `lua_state`, one entry per mod. Loading a save refills the same table, so a script may keep a reference to it.

* It holds booleans, strings, numbers and tables whose keys are either all strings or exactly 1 to n, up to 16 tables deep.
* A number with no fractional part loads back as an integer.
* Functions, cycles, mixed or gapped keys, NaN and text that is not UTF-8 are refused with a debugmsg naming the mod and key, and the mod's last saved state is written instead.
* State for a mod that is not loaded, or for any mod in a `CATA_LUA=0` build, is written back unchanged.
* Read it from `game_load` and `game_start` handlers, never at script load.

Per-character data that NPCs also need belongs in talker variables instead, which save with each character.

## Translation

Player-facing text belongs in JSON where possible. Text a script builds goes through the same lookups as C++:

```lua
ctx:add_msg(_("The weave folds back on itself."), "good")
ctx:add_msg(string.format(n_gettext("%d combination known.", "%d combinations known.", n), n))
```

`lang/update_pot.sh` extracts the literal arguments of `_()` and `n_gettext()` from every `.lua` file under `data/`, with any `-- ~` comment above as a translator note. Only string literals are extracted: `_(name)` translates at run time but never reaches the catalogue. Write non-ASCII characters as UTF-8 in the literal, not as `\u{...}` escapes, which xgettext 0.21 extracts wrongly. Source text is US English; the British English catalogue is built from it like any other text.

## Limits and errors

* Memory: 32 MiB for all scripts together.
* Instructions: 500,000 per call into Lua. A call that runs longer raises an error.
* Recursion: EoCs and Lua share one depth limit of 256 nested calls.
* Integer arguments reject fractions.
* Errors raise a debugmsg with a Lua traceback, naming the handler. A failing handler or query returns false or 0 to JSON.

## Testing

Lua tests live in `tests/cata_lua_test.cpp` and in each mod's own test file (`tests/magiclysm_spell_combo_test.cpp`, `tests/xedra_feeding_ledger_test.cpp`, `tests/mom_gateway_lua_test.cpp`). Patterns:

* `cata_lua::load_chunk_for_test(mod, chunk_name, code, &err)` loads a script as a test mod.
* `cata_lua::run_handler(name, d, args, &err)` runs a handler; `eval_condition` and `eval_math` run queries.
* `cata_lua::remove_event_handlers_for_test(mod)` drops a test mod's event handlers.
* Return early when `cata_lua::is_enabled()` is false, and for mod tests when the mod is not loaded.
* Clean up characters, globals and map changes in an `on_out_of_scope` guard so later tests start clean.
