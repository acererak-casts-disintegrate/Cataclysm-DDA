# Contributing to Bombastic Perks

## Rules for all content
* All contributions to the mod should revolve around perks, and core game items. Perks can give items, but a perk can't require a custom item that isn't provided by the perk.
* Standard perks must be just kinda okay.
* Any standard perk that's more than just kinda okay needs downsides or to be complex / niche.
* Playstyle perks can be much more powerful since players can potentially disable them.
* Perks should try to be funny and lean into the absurdity.

## Naming Convention
* Perks should have an ID of: `perk_[name_of_perk]`

## Adding
When adding stuff to the mod you should organize your files as follows:
* the perks (which are implemented as mutations) go in the `perks.json` file.
* any additional things for your perk: items, effects, spells, EOCs should be gathered in a single file called `[name_of_perk].json` in the `perkdata` folder.
* the perk's place in the menu and its requirements go in `lua/perks.lua`.

### The menu
Each perk is one row in `lua/perks.lua`, on the page it belongs to: the ID of its trait, then any requirements. The menu takes the name, description and price from the trait, the page and the player's settings, and writes the requirement text from the requirement itself, so there is no text to add.

```lua
add_perks("lifestyle", false, {
    { "perk_hauler" },
    { "perk_gymrat", needs.skill("swimming", 3) },
    { "perk_STR_UP_2", needs.upgrade_of("perk_STR_UP") },
})
```

A character must meet every requirement in the row.

| Requirement | Met when the character |
| ----------- | ---------------------- |
| `needs.skill(id, n)` | has the skill at level `n` or better |
| `needs.stat(name, n)` | has at least `n` in `"strength"`, `"dexterity"`, `"intelligence"` or `"perception"` |
| `needs.trait(id, ...)` | has any one of these traits or perks |
| `needs.no_trait(id, ...)` | has none of these traits |
| `needs.excludes(id, ...)` | has none of these perks; give each of them the same requirement in turn |
| `needs.upgrade_of(id)` | has the perk that this one replaces. It holds even when the player turns requirements off, and the lesser perk leaves the menu once this one is taken |
| `needs.proficiency(id)` | has the proficiency |
| `needs.spell(id, n)` | knows the spell at level `n` or better |
| `needs.any_spell()`, `needs.any_spell(n)` | knows any spell, or any at level `n` or better |
| `needs.any_of(need, need, ...)` | meets at least one of these requirements |
| `needs.at_least(n, value, label)` | reaches `n` in the whole number `value(ctx)`, which `label()` names |
| `needs.custom(met, text)` | makes `met(ctx)` return `true`; `text(ctx)` says what is needed |

Perks on the playstyle pages cost the playstyle price that the player sets, and are hidden when the player turns playstyle perks off. Every other perk costs 1 point.

`tests/bombastic_perks_menu_test.cpp` buys every perk in the list, so a wrong ID or a perk that cannot be gained fails there. Run it with `--mods=bombastic_perks`.

## Reasoning For The Above
* If everyone stays organized the mod should be easy to read, and contribute to.
* Players should be able to see all the perks that they could possibly get, and read their effects (even if they can't select them)
* The menu should have as little clutter as possible
