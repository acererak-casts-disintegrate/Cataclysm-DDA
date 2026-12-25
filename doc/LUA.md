# Lua scripting for mods

This fork embeds Lua 5.4 beside effect_on_conditions (EoCs). Lua is for logic that EoCs express badly: ordered histories, tables of rules, ranking, state that ages. Effects that change the world stay in JSON EoCs, which a script runs. Keep simple transforms, dialogue and single checks in JSON.

Builds compile Lua in with `CATA_LUA=1`, the default. A `CATA_LUA=0` build has no Lua at all.

Current users: Mind Over Matter's Nether Attunement consequences, Noetic Feedback Shunt, Gateway destinations, Slipstep and channeling success modifiers (`data/mods/MindOverMatter/lua/`; `gateway.lua` is the worked example of `ctx:menu`, `slipstep.lua` of the map and creature queries), Magiclysm's spell combinations (`data/mods/Magiclysm/lua/spell_combos.lua`), the Bombastic Perks menu (`data/mods/BombasticPerks/lua/`, nested menus and a service for other mods' perks) and Xedra Evolved's vampire feeding ledger (`data/mods/Xedra_Evolved/lua/feeding_ledger.lua`). They are working examples of everything below.

* [Loading scripts](#loading-scripts)
* [Calling Lua from JSON](#calling-lua-from-json)
* [The script environment](#the-script-environment)
* [`cata`](#cata)
* [Context: `ctx`](#context-ctx)
* [Talkers](#talkers)
* [Services from in-repo mods](#services-from-in-repo-mods)
* [Menus](#menus)
* [Map and creature queries](#map-and-creature-queries)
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
| `cata.mod_is_loaded(id)` | Whether the current world has the mod. |
| `cata.name_of(kind, id)`, `cata.description_of(kind, id)` | The name or description, in the player's language, of a `"trait"`, `"skill"`, `"spell"`, `"proficiency"` or `"recipe"` (a recipe's name is its result's). An unknown kind or id raises an error. Call them when you show the text rather than while scripts load: a later mod's data may not be loaded yet, and the player can change the language. |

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
| `ctx:ter(pos)`, `ctx:furn(pos)`, `ctx:fields(pos)` and the other map queries | What is at a map position, and the creatures near one ([Map and creature queries](#map-and-creature-queries)). |

## Talkers

Talkers are the characters, NPCs and monsters in a dialogue, and the creatures `ctx:creatures()` lists. A talker handle is valid only during the call that produced it; keeping one and using it later raises an error.

| Method | Returns |
| --- | --- |
| `t:id()` | The character id, the same number event fields give, or `nil` for a monster. |
| `t:pos()` | The absolute map position as `{ x, y, z }`. |
| `t:get_var(key)` | The talker's variable (EoC `u_key`), or `nil`. |
| `t:set_var(key, value)` | Action. Sets it; `nil` removes it. |
| `t:has_trait(id)`, `t:has_flag(id)`, `t:has_effect(id, bodypart)`, `t:has_bionic(id)` | Booleans. `bodypart` is optional; an unknown one raises an error. |
| `t:effect_intensity(id, bodypart)` | The effect's intensity, or -1 without it. `bodypart` is optional; an unknown one raises an error. |
| `t:vitamin(id)`, `t:skill(id)`, `t:spell_level(id)` | Integers. |
| `t:stat(name)` | The current value of `"strength"`, `"dexterity"`, `"intelligence"` or `"perception"`, with every bonus and penalty. |
| `t:highest_spell_level()` | The level of the best spell known, or -1 without one. |
| `t:spell_level_sum(class)` | The levels of every known spell of the class (a trait id such as `"PYROKINETIC"`), added up. |
| `t:has_proficiency(id)`, `t:knows_recipe(id)` | Booleans. An unknown id raises an error. `knows_recipe` counts recipes the character has memorized, not those in books nearby. |
| `t:power_j()` | Bionic power in joules. |
| `t:pain()` | Pain before painkillers, an integer, as `u_pain()` gives in EoC maths; 0 for a talker that is not a creature. |
| `t:kind()` | `"avatar"`, `"npc"`, `"monster"`, or `"other"` for an item, furniture or other talker. |
| `t:monster_type()` | The monster type id, such as `"mon_zombie"`, or `nil` for anything else. |
| `t:is_hallucination()` | Whether the creature is a hallucination; false for anything that is not a creature. |
| `t:hp_fraction()` | Current hit points over maximum, from 0 to 1. Characters count every body part. Raises an error for a talker that is not a creature. |
| `t:attitude_to(other)` | How this creature regards the talker `other`: `"hostile"`, `"neutral"` or `"friendly"`. Raises an error unless both are creatures. |
| `t:sees(target)` | Whether this creature can see `target`, a position or another creature's talker, by the game's own rules: light, sight range, obstacles, and clairvoyance for characters. Prefer the talker for a creature: a position counts as seen when its tile is, even if the creature on it is invisible, burrowed or hidden. NPCs and monsters do not see the player's hallucinations. False if either is outside the loaded map. Raises an error for a talker that is not a creature. `ctx:sees()` checks only for a clear line. |
| `t:endangered_at(pos)` | Whether this creature knows of something on the tile that would hurt it: a dangerous field it is not immune to, terrain such as lava or a pit, or a harmful trap that a character knows of. A trap nobody has found stays hidden. False outside the loaded map. Raises an error for a talker that is not a creature. |

## Services from in-repo mods

A service lets several mods extend one rule, where a `jmath_function` override allows only one: the last mod loaded wins. Fetch it at load time if your mod depends on the mod that publishes it, or from `cata.on_loaded` if that mod is optional; `cata.get_service` returns `nil` when it is not loaded.

`mom.success_modifiers` (Mind Over Matter) adds terms to the chance of channeling a power. `register(id, fn)` adds a modifier, or replaces the one with that id, and `unregister(id)` removes one and returns whether it was there.

```lua
cata.on_loaded(function()
    local success = cata.get_service("mom.success_modifiers")
    if not success then
        return
    end
    success.register("mymod.calm", function(ctx, spell_id)
        return ctx:u():has_effect("mymod_calm") and 4 or nil
    end)
end)
```

* `fn(ctx, spell_id)` runs as a query for the caster and the power's spell id, and returns the points to add to effective skill, or `nil` for none. Negative points make channeling harder.
* Effective skill runs from 0, certain failure, to 40, certain success. The caps of the Concentration proficiencies apply after every modifier, so none can lift a psion past them.
* It runs for each power whenever the game shows or rolls a failure chance, so keep it cheap.
* A modifier that raises an error, or returns anything but a finite number or `nil`, is reported once and dropped until data reloads. No modifier counts in the one evaluation that failed.
* A modifier registered or removed while the sum is being worked out counts from the next evaluation.

`data/mods/MindOverMatter/lua/bombastic_perks.lua` registers the Clear-Minded Channeling perk this way. Mind Over Matter also publishes `mom.nether_attunement`, for interceptors and consequences of Nether Attunement (see `nether_attunement.lua` and `feedback_shunt.lua`).

`bombastic.perks` (Bombastic Perks) adds perks and pages to the perk menu; see [Expanding Bombastic Perks With Mods](../data/mods/BombasticPerks/docs/expanding_with_mods.md).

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
* Each choice restarts the call's instruction and map budgets ([Limits and errors](#limits-and-errors)), so a script may show menus in a loop. Cancelling does not: leave the loop when `ctx:menu` returns `nil`.
* `selected` is the 1-based entry the menu opens on, for a menu shown again after a choice. A number past the end opens on the last entry.
* The player can search the entries' `text` with the list picker's own filter key (`/`).
* At most 200 entries. A malformed spec raises an error.
* Only the player sees menus: with an NPC or monster as alpha, or no alpha, it returns `nil` at once. A script that NPCs also run must choose for them.
* It is refused in queries and conditions, and inside `cata.on_event()` handlers, including anything they run, so a menu never appears in the middle of a turn. Open menus from handlers that a player action starts: a spell, an activated item or mutation, a dialogue response.

Tests cannot show a screen. `cata_lua::set_menu_answers_for_test({ 2, 0 })` queues answers (an index, or 0 to cancel) that menus take in turn; while answers are active, a menu with none left raises an error, as does a cancel or disabled answer to a menu that cannot be cancelled. A menu opened in a test without queued answers raises an error. `cata_lua::last_menu_for_test()` returns the last menu as the script built it, and `clear_menu_answers_for_test()` ends the mode.

## Map and creature queries

These read the map and the creatures on it. None changes anything, so all of them work in queries and conditions as well as in handlers. Positions are absolute `{ x, y, z }` tables, the form `t:pos()` and events give.

| Function | Returns |
| --- | --- |
| `ctx:ter(pos)` | The terrain id, such as `"t_floor"`. |
| `ctx:furn(pos)` | The furniture id, or `nil` where there is none. |
| `ctx:fields(pos)` | An array of `{ id, intensity, dangerous }`, one per field on the tile; empty for none. `dangerous` is true for a field that harms creatures in it. |
| `ctx:has_flag(pos, flag)` | Whether the terrain or furniture has the flag, such as `"WALL"` or `"DEEP_WATER"`. |
| `ctx:passable(pos)` | Whether the tile's move cost is above 0. It does not check for a floor, deep water or a creature already there: open air above the ground is passable. |
| `ctx:has_floor(pos)` | Whether the tile has a floor or something to stand on, so a creature there would not fall. |
| `ctx:move_cost(pos)` | The tile's move cost; 0 is impassable. |
| `ctx:sees(from, to, range)` | Whether there is a clear line of sight from one position to the other, within `range` (default and maximum 60). Light and the viewer's eyesight do not count. It reads the game's sight cache, which is rebuilt each turn, so a wall an EoC destroyed in the same call still blocks sight, and in a `game_load` handler, which runs before the cache is first built, nothing is in sight. |
| `ctx:cover(from, to)` | The cover, as a percentage, that the obstacle next to `to` gives a creature there against one at `from`; 0 for none. It is the cover the game uses to hide a crouching or prone creature. |
| `ctx:distance(from, to)` | The game's distance in tiles, following the circular-distance option. It is exact at any range. |
| `ctx:creatures(pos, radius)` | Every living creature within `radius` (0 to 60), the player, the creature at `pos` and hallucinations included, as talkers, nearest first. Creatures at the same distance come in position order, a rider before its mount. |

* Positions outside the loaded map (the area around the player) read as empty: `ter` and `furn` return `nil`, `fields` an empty array, `has_flag`, `passable` and `sees` false, `move_cost` and `cover` 0. A malformed position raises an error.
* A creature talker from a handler may call action methods such as `t:set_var`; one from a query may not, as with `ctx:u()`.
* Hallucinations are listed, since the player sees them too. A script that must ignore them checks `t:is_hallucination()`; one whose choice the player can see should think about whether that gives the hallucination away.
* `ctx:run_eoc()` can kill or move creatures, so it invalidates every creature talker that `ctx:creatures()` returned before it. Call `ctx:creatures()` again afterwards.
* Monsters have no id, so a script cannot follow one between calls. Work out rankings fresh each time.

```lua
-- The nearest hostile creature that the player can see, or nil.
local function nearest_threat(ctx)
    local u = ctx:u()
    for _, t in ipairs(ctx:creatures(u:pos(), 20)) do
        if t:attitude_to(u) == "hostile" and u:sees(t) then
            return t
        end
    end
end
```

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

Do not use `_` as a throwaway variable in a function that also translates: `for _, row in ipairs(rows)` hides the translation function inside the loop, and calling it there raises an error.

## Limits and errors

* Memory: 32 MiB for all scripts together.
* Instructions: 500,000 per call into Lua. A call that runs longer raises an error.
* Map queries: 250,000 tiles per call into Lua. Each tile query costs 1, `ctx:sees()` 1 plus the distance up to its range, `t:sees()` 1 plus the distance up to 60, and `ctx:creatures()` 1 per creature in the loaded map plus 1 per creature returned. A call that spends more raises an error. Every query on every tile within 20 of the player fits in both limits with room to spare.
* Recursion: EoCs and Lua share one depth limit of 256 nested calls.
* Integer arguments reject fractions.
* Errors raise a debugmsg with a Lua traceback, naming the handler. A failing handler or query returns false or 0 to JSON.

## Testing

Lua tests live in `tests/cata_lua_test.cpp`, `tests/cata_lua_map_query_test.cpp` and in each mod's own test file (`tests/magiclysm_spell_combo_test.cpp`, `tests/xedra_feeding_ledger_test.cpp`, `tests/bombastic_perks_menu_test.cpp`, `tests/mom_gateway_lua_test.cpp`, `tests/mom_slipstep_lua_test.cpp`, `tests/mom_success_modifier_lua_test.cpp`). Patterns:

* `cata_lua::load_chunk_for_test(mod, chunk_name, code, &err)` loads a script as a test mod.
* `cata_lua::run_handler(name, d, args, &err)` runs a handler; `eval_condition` and `eval_math` run queries.
* `cata_lua::remove_event_handlers_for_test(mod)` drops a test mod's event handlers.
* Return early when `cata_lua::is_enabled()` is false, and for mod tests when the mod is not loaded.
* Clean up characters, globals and map changes in an `on_out_of_scope` guard so later tests start clean.
