-- Magiclysm spell combinations.
--
-- Casting two spells in a set order, close together, fires a combination.  Each combination's
-- effect is a JSON EoC in effect_on_conditions/spellcasting/spell_combos.json; this script only
-- decides when one fires.  Discovered combinations and cooldowns live in cata.store, so they
-- survive a save and reload.
--
-- Rules:
--   * Order matters: the first spell must be cast before the second.
--   * The second cast must complete within WINDOW turns of the first.
--   * Both spells must be difficulty 1 or higher and belong to a school.
--   * Each combination has its own cooldown per caster; there is no shared lockout.
--   * A same-school combination also needs both casts to land within NEAR tiles of each other,
--     or within the row's `near(first)` tiles when it has one.
--   * Firing a combination forgets the caster's recent casts, so one cast never counts twice.
--   * NPC casters trigger combinations as the avatar does.

local WINDOW = 10    -- turns from the first cast completing to the second completing
local COOLDOWN = 600 -- turns (10 minutes), per combination and caster
local NEAR = 1       -- tiles between the two targets of a same-school combination
local REMEMBERED = 4 -- recent casts kept per caster

local function set_of(list)
    local set = {}
    for _, id in ipairs(list) do
        set[id] = true
    end
    return set
end

local KELVINIST_COLD = set_of({
    "ice_spike", "cone_cold", "frost_spray", "chilling_touch", "freezing_touch", "hoary_blast",
})
local KELVINIST_HEAT = set_of({
    "point_flare", "fireball", "burning_hands", "kelvinist_firebolt", "kelvinist_flamebreath",
})

-- One row per combination.  `first` and `second` match a cast by school ({ school = trait id })
-- or by spell ({ spells = set of spell ids }).  When one cast completes several rows, the
-- first row wins, so the more specific same-school rows come first.
local COMBOS = {
    {
        id = "thermal_shock", eoc = "EOC_MAGICLYSM_COMBO_THERMAL_SHOCK", same_target = true,
        first = { spells = KELVINIST_COLD }, second = { spells = KELVINIST_HEAT },
    },
    {
        id = "charged_mist", eoc = "EOC_MAGICLYSM_COMBO_CHARGED_MIST", same_target = true,
        first = { spells = set_of({ "stormshaper_wall_of_fog" }) },
        second = { spells = set_of({ "jolt", "lightning_bolt" }) },
    },
    {
        -- Seismic Stomp is centred on the caster, so the bolt may hit anything inside its blast:
        -- radius 3 at level 0, 1 more per level, at most 12 (earthshaper.json).
        id = "crushing_blow", eoc = "EOC_MAGICLYSM_COMBO_CRUSHING_BLOW", same_target = true,
        near = function(first)
            return math.min(12, 3 + first.level)
        end,
        first = { spells = set_of({ "seismic_stomp" }) },
        second = { spells = set_of({ "eshaper_rockbolt", "eshaper_piercing_bolt" }) },
    },
    {
        id = "impaling_thicket", eoc = "EOC_MAGICLYSM_COMBO_IMPALING_THICKET", same_target = true,
        first = { spells = set_of({ "druid_veggrasp" }) },
        second = { spells = set_of({ "druid_rootstrike" }) },
    },
    {
        id = "marked_strike", eoc = "EOC_MAGICLYSM_COMBO_MARKED_STRIKE", same_target = true,
        first = { spells = set_of({ "magus_light_target" }) },
        second = { spells = set_of({ "magic_missile", "magus_mana_bolt", "focused_bolt" }) },
    },
    {
        id = "exsanguinate", eoc = "EOC_MAGICLYSM_COMBO_EXSANGUINATE", same_target = true,
        first = { spells = set_of({ "bleed" }) },
        second = { spells = set_of({ "rupture" }) },
    },
    {
        id = "ionised_beam", eoc = "EOC_MAGICLYSM_COMBO_IONISED_BEAM", same_target = true,
        first = { spells = set_of({ "taze" }) },
        second = { spells = set_of({ "laze" }) },
    },
    {
        id = "dissolve", eoc = "EOC_MAGICLYSM_COMBO_DISSOLVE", same_target = true,
        first = { spells = set_of({ "biomancer_paralytic_dart" }) },
        second = { spells = set_of({ "bio_acidicspray" }) },
    },
    {
        id = "thermal_fracture", eoc = "EOC_MAGICLYSM_COMBO_THERMAL_FRACTURE",
        first = { school = "KELVINIST" }, second = { school = "EARTHSHAPER" },
    },
    {
        id = "overclock", eoc = "EOC_MAGICLYSM_COMBO_OVERCLOCK",
        first = { school = "STORMSHAPER" }, second = { school = "TECHNOMANCER" },
    },
    {
        id = "grave_bloom", eoc = "EOC_MAGICLYSM_COMBO_GRAVE_BLOOM",
        first = { school = "ANIMIST" }, second = { school = "DRUID" },
    },
    {
        id = "quickened_flesh", eoc = "EOC_MAGICLYSM_COMBO_QUICKENED_FLESH",
        first = { school = "MAGUS" }, second = { school = "BIOMANCER" },
    },
}

-- Recent qualifying casts per caster, oldest first, keyed by character id as a string.  Not
-- saved: a combination window is a few turns.
local recent = {}

local function forget_recent_casts()
    recent = {}
end

local function matches(spec, cast)
    if spec.school ~= nil then
        return cast.school == spec.school
    end
    return spec.spells[cast.spell] == true
end

local function near(a, b, radius)
    return a.z == b.z and math.abs(a.x - b.x) <= radius and math.abs(a.y - b.y) <= radius
end

local function targets_match(combo, first, cast)
    if not combo.same_target then
        return true
    end
    local radius = combo.near and combo.near(first) or NEAR
    return near(first.target, cast.target, radius)
end

-- The caster's casts still inside the window.  A cast stamped after now (the clock was set
-- back) is dropped too.
local function casts_in_window(key, now)
    local kept = {}
    for _, cast in ipairs(recent[key] or {}) do
        if cast.turn <= now and now - cast.turn <= WINDOW then
            kept[#kept + 1] = cast
        end
    end
    return kept
end

-- The caster's running cooldowns, with expired ones removed.  A cooldown that ends more than
-- COOLDOWN turns from now (the clock was set back) counts as expired.
local function cooldowns_of(key, now)
    local all = cata.store.cooldowns
    local mine = all and all[key]
    if mine == nil then
        return nil
    end
    for id, ready_at in pairs(mine) do
        if ready_at <= now or ready_at - now > COOLDOWN then
            mine[id] = nil
        end
    end
    if next(mine) == nil then
        all[key] = nil
        return nil
    end
    return mine
end

local function fire(ctx, ev, key, combo, now)
    local store = cata.store
    store.cooldowns = store.cooldowns or {}
    store.cooldowns[key] = store.cooldowns[key] or {}
    store.cooldowns[key][combo.id] = now + COOLDOWN

    store.discovered = store.discovered or {}
    store.discovered[key] = store.discovered[key] or {}
    local first_time = not store.discovered[key][combo.id]
    store.discovered[key][combo.id] = true

    local level = math.max(0, ctx:u():spell_level(ev.spell))
    ctx:run_eoc(combo.eoc, { combo_level = level, combo_discovered = first_time and 1 or 0 })
end

cata.on_event("character_casts_spell", function(ctx, ev)
    if ev.character < 0 or ev.difficulty < 1 or ev.school == "NONE" or not ctx:has_alpha() then
        return
    end
    local now = cata.turn()
    local key = tostring(ev.character)
    local cast = {
        spell = ev.spell,
        school = ev.school,
        turn = now,
        level = math.max(0, ctx:u():spell_level(ev.spell)),
        target = { x = ev.target.x, y = ev.target.y, z = ev.target.z },
    }
    local casts = casts_in_window(key, now)
    local cooldowns = cooldowns_of(key, now) or {}
    for _, combo in ipairs(COMBOS) do
        if cooldowns[combo.id] == nil and matches(combo.second, cast) then
            for i = #casts, 1, -1 do
                local first = casts[i]
                if matches(combo.first, first) and targets_match(combo, first, cast) then
                    recent[key] = nil
                    fire(ctx, ev, key, combo, now)
                    return
                end
            end
        end
    end
    casts[#casts + 1] = cast
    if #casts > REMEMBERED then
        table.remove(casts, 1)
    end
    recent[key] = casts
end)

-- Recent casts belong to the game they were cast in.
cata.on_event("game_load", forget_recent_casts)
cata.on_event("game_start", forget_recent_casts)
