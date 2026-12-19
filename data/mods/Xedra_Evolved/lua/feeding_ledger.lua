-- Xedra Evolved: vampire feeding ledger.
--
-- Every feed is recorded on the feeder as a short history of what they fed on and when.
-- Feeding on several kinds of blood over the last three days gives a morale bonus and
-- lengthens the post-feed window (effect_drank_blood_recently), which keeps cravings away
-- and lifts the "barred from mortal joys" weakness.  The effects are the JSON EoC
-- EOC_XE_FEEDING_LEDGER_APPLY; this script only keeps the history and works out the sizes.
--
-- The history is a character variable, so it is saved with the character and NPC vampires
-- keep their own.  Bagged blood is recorded from the character_eats_item event; live feeds
-- are recorded by EOC_XE_FEEDING_LEDGER_RECORD_LIVE, which the JSON feeding EoCs run after
-- setting the character variable xe_feed_kind.
--
-- Bagged blood's lower yield and its morale step-down are JSON (EOC_VAMPIRE_GAIN_BLOOD_VITAMIN),
-- so they also work in builds without Lua.

local WINDOW = 3 * 24 * 60 * 60 -- turns a feed counts towards variety (3 days)
local MAX_ENTRIES = 20          -- feeds kept per character
local MINUTES_PER_STEP = 10     -- window bonus for a live feed and for each extra kind
local MAX_WINDOW_BONUS = 40     -- minutes

local LEDGER_VAR = "xe_feeding_ledger"
local KIND_VAR = "xe_feed_kind"
local KNOWN_VAR = "xe_varied_palate_known"

-- Bagged blood item -> kind.  vampire_blood is left out: Anathema has its own system for it.
local BAGGED_KINDS = {
    blood = "human",
    demihuman_blood = "demihuman",
    mutant_human_blood = "mutant",
    fae_blood = "fae",
}

local LIVE_KINDS = { human = true, fae = true, feral = true, renfield = true }

-- Morale for the number of different kinds fed on in the window.
local function variety_morale(kinds)
    if kinds >= 4 then
        return 15
    elseif kinds == 3 then
        return 10
    elseif kinds == 2 then
        return 5
    end
    return 0
end

-- The ledger is stored as "kind:turn:live;kind:turn:live;...", live being 1 or 0.
local function parse(text)
    local entries = {}
    if type(text) ~= "string" then
        return entries
    end
    for kind, turn, live in string.gmatch(text, "([%a_]+):(%-?%d+):([01])") do
        entries[#entries + 1] = { kind = kind, turn = tonumber(turn), live = live == "1" }
    end
    return entries
end

local function serialise(entries)
    local parts = {}
    for i, e in ipairs(entries) do
        parts[i] = e.kind .. ":" .. string.format("%d", e.turn) .. ":" .. (e.live and "1" or "0")
    end
    return table.concat(parts, ";")
end

local function record(ctx, u, kind, live)
    local now = cata.turn()
    local kept = {}
    for _, e in ipairs(parse(u:get_var(LEDGER_VAR))) do
        -- Drop feeds that have aged out, and any from the future (a save edited by hand).
        if e.turn <= now and now - e.turn < WINDOW then
            kept[#kept + 1] = e
        end
    end
    kept[#kept + 1] = { kind = kind, turn = now, live = live }
    while #kept > MAX_ENTRIES do
        table.remove(kept, 1)
    end
    u:set_var(LEDGER_VAR, serialise(kept))

    local seen, kinds = {}, 0
    for _, e in ipairs(kept) do
        if not seen[e.kind] then
            seen[e.kind] = true
            kinds = kinds + 1
        end
    end

    local window = (kinds - 1) * MINUTES_PER_STEP
    if live then
        window = window + MINUTES_PER_STEP
    end
    window = math.min(window, MAX_WINDOW_BONUS)

    local discovered = 0
    if kinds >= 2 and u:get_var(KNOWN_VAR) ~= 1 then
        u:set_var(KNOWN_VAR, 1)
        discovered = 1
    end

    ctx:run_eoc("EOC_XE_FEEDING_LEDGER_APPLY", {
        variety_morale = variety_morale(kinds),
        window_minutes = window,
        palate_discovered = discovered,
    })
end

local function is_blood_drinker(u)
    return u:has_trait("VAMPIRE") or u:has_trait("DHAMPIR_TRAIT") or u:has_effect("vampire_virus")
end

-- Runs after the JSON character_eats_item EoCs, so the blood itself has already been gained.
cata.on_event("character_eats_item", function(ctx, ev)
    local kind = BAGGED_KINDS[ev.itype]
    if not kind or not ctx:has_alpha() then
        return
    end
    local u = ctx:u()
    if not is_blood_drinker(u) then
        return
    end
    record(ctx, u, kind, false)
end)

cata.register_handler("xe.feeding_ledger.record_live", function(ctx)
    if not ctx:has_alpha() then
        return
    end
    local u = ctx:u()
    local kind = u:get_var(KIND_VAR)
    u:set_var(KIND_VAR, nil)
    if not LIVE_KINDS[kind] then
        return
    end
    record(ctx, u, kind, true)
end)

-- EOC_XE_FEEDING_LEDGER_RECORD_LIVE only calls into Lua while this global is 1.  The JSON
-- game_load and game_start EoCs reset it to 0 first, so a build without Lua never calls in.
local function mark_loaded(ctx)
    ctx:set_global("xe_feeding_ledger_lua", 1)
end

cata.on_event("game_load", mark_loaded)
cata.on_event("game_start", mark_loaded)
