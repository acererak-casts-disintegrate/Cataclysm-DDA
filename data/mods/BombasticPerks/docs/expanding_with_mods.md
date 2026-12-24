# Expanding Bombastic Perks With Mods

A perk from another mod is a trait like any other, plus an entry in the perk menu. The menu publishes the Lua service `bombastic.perks` for those entries. [doc/LUA.md](../../../../doc/LUA.md) covers Lua scripts in mods.

## Adding the perk

*You don't need to worry about whether Bombastic Perks is in the mod list. Without it there is no service, and the script does nothing.*

Add a script to your mod and list it in `modinfo.json`:

```json
"lua_scripts": [ "lua/bombastic_perks.lua" ],
"lua_optional": true
```

Leave out `lua_optional` if your mod has other scripts that it cannot work without.

```lua
cata.on_loaded(function()
    local bombastic = cata.get_service("bombastic.perks")
    if not bombastic then
        return
    end
    local needs = bombastic.needs
    bombastic.register({
        id = "perk_my_perk",
        page = "lifestyle",
        needs = { needs.skill("survival", 4), needs.no_trait("SQUEAMISH") },
    })
end)
```

`register` takes:

| Field | Meaning |
| ----- | ------- |
| `id` | The ID of the trait. |
| `page` | `"lifestyle"`, `"playstyle"`, `"stormwrought"`, `"metamagic"` or a page of your own. |
| `needs` | Optional list of requirements; [contributing.md](contributing.md#the-menu) lists them all. |
| `playstyle` | Optional. `true` for a perk that costs the playstyle price and is hidden when the player turns playstyle perks off. The page does not set this. |
| `visible` | Optional `fn(ctx)`. The perk is listed only when it returns `true`. Use it for perks that would make no sense to this character, and `needs` for those they could work towards. |

To put your perks on a page of their own, add the page first:

```lua
bombastic.add_page({
    id = "mymod",
    name = function()
        return _("My mod's perks")
    end,
})
```

`data/mods/MindOverMatter/lua/bombastic_perks.lua` is a worked example with a page of its own, and `data/mods/Magiclysm/lua/bombastic_perks.lua` one that uses `visible`.

Then you just need to implement your perks.
