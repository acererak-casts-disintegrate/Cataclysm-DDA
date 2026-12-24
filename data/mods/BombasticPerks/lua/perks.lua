-- This mod's own perks, a page at a time: the trait's id, then its requirements.

local registry = require("registry")
local needs = registry.needs

local function add_perks(page, playstyle, rows)
    for _, row in ipairs(rows) do
        registry.register({
            id = row[1],
            page = page,
            playstyle = playstyle,
            needs = { table.unpack(row, 2) },
        })
    end
end

registry.add_page({
    id = "lifestyle",
    name = function()
        return _("Lifestyle perks")
    end,
})
registry.add_page({
    id = "playstyle",
    name = function()
        return _("Playstyle perks")
    end,
})
registry.add_page({
    id = "stormwrought",
    name = function()
        return _("Playstyle perks: Stormwrought")
    end,
})

add_perks("lifestyle", false, {
    { "perk_STR_UP" },
    { "perk_STR_UP_2", needs.upgrade_of("perk_STR_UP") },
    { "perk_DEX_UP" },
    { "perk_DEX_UP_2", needs.upgrade_of("perk_DEX_UP") },
    { "perk_INT_UP" },
    { "perk_INT_UP_2", needs.upgrade_of("perk_INT_UP") },
    { "perk_PER_UP" },
    { "perk_PER_UP_2", needs.upgrade_of("perk_PER_UP") },
    { "perk_sight_beyond_sight", needs.stat("perception", 13) },
    { "perk_mighty_thews", needs.stat("strength", 13) },
    { "perk_pantherish_grace", needs.stat("dexterity", 13) },
    { "perk_eagle_eyes", needs.stat("perception", 13) },
    { "perk_holdout_pocket" },
    { "perk_built_tough" },
    { "perk_hauler" },
    { "perk_vacationer" },
    { "perk_gymrat", needs.skill("swimming", 3) },
    { "perk_bellringer", needs.any_of(needs.skill("unarmed", 4), needs.skill("bashing", 4)) },
    { "perk_safety_net" },
    { "perk_lucky_dodge" },
    { "perk_thick_skull" },
    {
        "perk_way_openpalm",
        needs.skill("unarmed", 2),
        needs.skill("cutting", 1),
        needs.excludes("perk_way_closedfist", "perk_way_pinchedfingers"),
    },
    {
        "perk_way_closedfist",
        needs.skill("unarmed", 2),
        needs.skill("bashing", 1),
        needs.excludes("perk_way_openpalm", "perk_way_pinchedfingers"),
    },
    {
        "perk_way_pinchedfingers",
        needs.skill("unarmed", 2),
        needs.skill("stabbing", 1),
        needs.excludes("perk_way_closedfist", "perk_way_openpalm"),
    },
    { "perk_bloody_mess", needs.excludes("perk_surgical_strikes") },
    {
        "perk_surgical_strikes",
        needs.any_of(needs.skill("melee", 2), needs.skill("gun", 2)),
        needs.excludes("perk_bloody_mess"),
    },
    { "perk_quickdraw", needs.skill("pistol", 2) },
    { "perk_vengeful" },
    {
        "perk_undying_loyalty",
        needs.trait("SOCIAL1", "SOCIAL2"),
        needs.no_trait("PRED1", "PRED2", "PRED3", "PRED4", "SAPIOVORE"),
    },
    { "perk_ghost_stealth" },
    { "perk_big_eater" },
    { "perk_tuck_and_roll" },
    {
        "perk_grit_your_teeth",
        needs.trait("perk_built_tough"),
        needs.no_trait("MORE_PAIN", "MORE_PAIN2", "MORE_PAIN3"),
    },
    { "perk_recycler", needs.skill("survival", 4) },
    { "perk_tingly" },
    { "perk_static_stockpile", needs.trait("perk_tingly") },
    { "perk_jumpy" },
    { "perk_quick_recovery", needs.stat("dexterity", 10) },
    { "perk_hobbyist" },
    { "perk_non_combatant", needs.trait("PACIFIST") },
    { "perk_troubleseeker" },
    { "perk_blood_drinker", needs.no_trait("SQUEAMISH", "VEGETARIAN", "HERBIVORE", "VEGAN") },
    { "perk_blood_drinking_heal", needs.trait("perk_blood_drinker") },
    { "perk_long_shot", needs.stat("perception", 10) },
    { "perk_absit_invidia", needs.trait("SPIRITUAL") },
    { "perk_firstest_aid", needs.skill("firstaid", 4) },
    { "perk_popeye" },
    { "perk_crafty_hands" },
    { "perk_sleepy" },
    { "perk_early_to_rise" },
    { "perk_duck_and_weave", needs.stat("dexterity", 12) },
    { "perk_perfect_time" },
    { "perk_all_terrain" },
    { "perk_bedtime_reader", needs.no_trait("HATES_BOOKS", "ILLITERATE") },
    { "perk_chainsmoker" },
    { "perk_praise" },
    { "perk_belowthebelt", needs.skill("melee", 1) },
    { "perk_thickblood" },
    { "perk_dream_armor" },
    { "perk_redrage" },
    { "perk_peer_pressure" },
    { "perk_poison_painkill" },
    { "perk_unopenable_grip" },
    { "perk_radio_infusion" },
    { "perk_dice_addition_damage", needs.trait("PROF_DICEMASTER") },
})

add_perks("playstyle", true, {
    { "perk_frakenstein", needs.skill("electronics", 4), needs.skill("firstaid", 4) },
    { "perk_jugg" },
    { "perk_olde_guns" },
    { "revolvers_are_cool" },
    { "22_is_cool" },
    { "perk_empath" },
    { "perk_chainsaw" },
    { "perk_eating_window" },
    { "perk_moonstruck" },
    { "perk_rage_against_unnatural" },
    { "perk_nocturnal" },
    { "perk_skeleton" },
    { "perk_ascetic_empowerment", needs.no_trait("GOURMAND") },
    { "perk_speedballing" },
    { "perk_flawless_memory" },
    { "perk_forge_blood" },
})

-- Each rules out the other five.
local stormwrought = { "bird", "feline", "insect", "lupine", "plant", "spider" }
local stormwrought_rows = {}
for i, animal in ipairs(stormwrought) do
    local others = {}
    for _, other in ipairs(stormwrought) do
        if other ~= animal then
            others[#others + 1] = "perk_portal_storm_mutator_" .. other
        end
    end
    stormwrought_rows[i] = {
        "perk_portal_storm_mutator_" .. animal,
        needs.excludes(table.unpack(others)),
    }
end
add_perks("stormwrought", true, stormwrought_rows)

registry.add_page({
    id = "metamagic",
    name = function()
        return _("Metamagic perks")
    end,
})

-- The metamagic perks change only Magiclysm's spells.
local function with_magiclysm()
    return cata.mod_is_loaded("magiclysm")
end

for _, row in ipairs({
    { "perk_metamagic_quicken", needs.any_spell(2) },
    { "perk_metamagic_widen", needs.any_spell(2) },
    { "perk_metamagic_reach", needs.any_spell(2) },
    { "perk_metamagic_silent", needs.any_spell(2) },
    { "perk_metamagic_still", needs.any_spell(2) },
    { "perk_metamagic_careful", needs.any_spell() },
    { "perk_metamagic_efficient", needs.any_spell() },
    { "perk_metamagic_intuitive", needs.any_spell(8) },
}) do
    registry.register({
        id = row[1],
        page = "metamagic",
        needs = { row[2] },
        visible = with_magiclysm,
    })
end
