-- Mind Over Matter: [Ψ]Gateway destinations, also used by [Ψ]Dilated Gateway and [Ψ]Relocation.
--
-- Replaces the ten copies of each per-slot EoC (selector, teleport, attune, attune success,
-- dilated select, relocation select) with one slot list.  Gameplay pieces stay in JSON EoCs in
-- powers/teleportation_eoc.json; this script builds the menus and keeps the slots.
--
-- Slot n is the character variables gateway_destination_<n> (a position) and
-- gateway_destination_name_<n> (its name), as the JSON version kept them, so destinations
-- attuned before this script carry over.
--
-- Slots: one at spell level 0, then one per LEVELS_PER_SLOT levels, scaled by Good Memory
-- (x1.2) and Forgetful (/1.33).  There is no fixed cap: the spell's maximum level,
-- 1.5 x Intelligence, bounds how far it can be trained.  A lower Intelligence later does not
-- take levels away.  A destination stored in a slot past the current count (after Forgetful is
-- gained, Good Memory lost or the power's level lowered) can still be travelled to, but not
-- re-attuned.

local SPELL = "teleport_gateway"
local LEVELS_PER_SLOT = 2
-- Slots a save from the JSON version can hold, searched for destinations stored before
-- gateway_highest_slot was kept.
local JSON_SLOTS = 10
-- ctx:menu() takes at most 200 entries.
local MAX_SHOWN = 200

local function destination_var(n)
    return "gateway_destination_" .. n
end

local function name_var(n)
    return "gateway_destination_name_" .. n
end

local function spell_level(u)
    return math.max(0, u:spell_level(SPELL))
end

local function slot_count(u)
    local memory = 1
    if u:has_trait("GOODMEMORY") then
        memory = memory * 1.2
    end
    if u:has_trait("FORGETFUL") then
        memory = memory / 1.33
    end
    -- The small margin keeps 5 x 1.2 / 2 from landing just under 3.
    return math.floor(spell_level(u) * memory / LEVELS_PER_SLOT + 1e-9) + 1
end

-- The highest slot holding a destination, or 0.
local function highest_stored(u)
    local highest = math.max(0, math.tointeger(u:get_var("gateway_highest_slot")) or 0)
    for n = highest + 1, JSON_SLOTS do
        if type(u:get_var(destination_var(n))) == "table" then
            highest = n
        end
    end
    return highest
end

local function destination_of(u, n)
    local pos = u:get_var(destination_var(n))
    if type(pos) ~= "table" then
        return nil
    end
    local name = u:get_var(name_var(n))
    if type(name) ~= "string" or name == "" then
        name = string.format(_("Destination %d"), n)
    end
    return pos, name
end

-- Keys 1 to 9 and 0 for the first ten slots, as the JSON menus had; later slots get theirs
-- assigned.
local function slot_key(n)
    if n <= 9 then
        return tostring(n)
    elseif n == JSON_SLOTS then
        return "0"
    end
    return nil
end

local function travel(ctx, pos)
    local carried = ctx:u():get_var("teleport_total_carried_volume")
    if type(carried) == "number" and carried >= 0 then
        ctx:run_eoc("EOC_TELEPORT_GATEWAY_TELEPORT", { gateway_target = pos })
    else
        ctx:run_eoc("EOC_TELEPORTER_GATEWAY_MESSAGE_CARRYING_TOO_MUCH")
    end
end

local function attune(ctx, n)
    local u = ctx:u()
    ctx:run_eoc("EOC_TELEPORT_GATEWAY_ATTUNE")
    -- Numbers each attunement, so a cancelled one's queued success cannot finish a later one.
    local seq = (math.tointeger(u:get_var("gateway_attune_seq")) or 0) + 1
    u:set_var("gateway_attune_seq", seq)
    local seconds = 28800 - math.min(27000, spell_level(u) * 1200)
    ctx:queue_eoc("EOC_TELEPORT_GATEWAY_ATTUNE_SUCCESS", seconds, {
        gateway_slot = n,
        gateway_default_name = string.format(_("Destination %d"), n),
        gateway_attune_seq = seq,
    })
end

-- A menu of the attuned destinations, labelled with `label` (a format taking the name).
-- Returns the chosen destination's position, or nil.
local function pick_attuned(ctx, label, desc)
    local u = ctx:u()
    local entries = {}
    local positions = {}
    for n = 1, math.min(highest_stored(u), MAX_SHOWN) do
        local pos, name = destination_of(u, n)
        if pos ~= nil then
            entries[#entries + 1] = {
                text = string.format(label, name),
                desc = desc,
                key = slot_key(n),
            }
            positions[#entries] = pos
        end
    end
    if #entries == 0 then
        ctx:add_msg(_("You have not attuned to any destination."), "bad")
        return nil
    end
    local choice = ctx:menu({ entries = entries })
    return choice and positions[choice]
end

-- The menu for one slot: travel there, or attune it to where the caster stands.
local function slot_menu(ctx, n, can_attune)
    local u = ctx:u()
    local pos, name = destination_of(u, n)
    local entries = {}
    local actions = {}
    if pos ~= nil then
        entries[#entries + 1] = {
            text = string.format(_("Destination: %s"), name),
            desc = string.format(_("Teleport to %s."), name),
            key = "1",
        }
        actions[#entries] = function()
            travel(ctx, pos)
        end
    end
    entries[#entries + 1] = {
        text = _("Attune to Area"),
        desc = _("Attune to a new destination."),
        key = "2",
        disabled = not can_attune and _("You cannot hold this many destinations.  Raise your Gateway level to attune here again."),
    }
    actions[#entries] = function()
        attune(ctx, n)
    end
    local choice = ctx:menu({ entries = entries })
    if choice ~= nil then
        actions[choice]()
    end
end

-- [Ψ]Gateway: EOC_TELEPORT_GATEWAY_SELECTOR runs this after its carried volume check.
cata.register_handler("mom.gateway.open", function(ctx)
    local u = ctx:u()
    if u == nil then
        return
    end
    local count = slot_count(u)
    local shown = math.min(math.max(count, highest_stored(u)), MAX_SHOWN)
    local entries = {}
    for n = 1, shown do
        local pos, name = destination_of(u, n)
        local entry = { key = slot_key(n) }
        if pos ~= nil then
            entry.text = string.format(_("Gateway: %s"), name)
        else
            entry.text = _("Gateway: not attuned")
        end
        if n <= count then
            entry.desc = _("Teleport/Attune to a destination.")
        elseif pos ~= nil then
            entry.desc = _("Teleport to this destination.  You cannot hold this many destinations, so it cannot be attuned again.")
        else
            entry.disabled = _("You cannot hold this many destinations.")
        end
        entries[n] = entry
    end
    local choice = ctx:menu({ entries = entries })
    if choice ~= nil then
        slot_menu(ctx, choice, choice <= count)
    end
end)

-- EOC_TELEPORT_GATEWAY_ATTUNE_SUCCESS runs this once the caster has named the destination.
cata.register_handler("mom.gateway.attuned", function(ctx, args)
    local u = ctx:u()
    local n = math.tointeger(args.slot)
    if u == nil or n == nil or n < 1 then
        return
    end
    local name = args.name
    if type(name) ~= "string" or name == "" then
        name = string.format(_("Destination %d"), n)
    end
    u:set_var(name_var(n), name)
    u:set_var(destination_var(n), u:pos())
    if n > (math.tointeger(u:get_var("gateway_highest_slot")) or 0) then
        u:set_var("gateway_highest_slot", n)
    end
    ctx:run_eoc("EOC_TELEPORTER_ATTUNED_MESSAGE")
end)

-- [Ψ]Dilated Gateway: the caster and everyone adjacent go to an attuned destination.
cata.register_handler("mom.gateway.dilated", function(ctx)
    if ctx:u() == nil then
        return
    end
    local pos = pick_attuned(ctx, _("Dilated Gateway: %s"), _("Teleport target to a destination."))
    if pos ~= nil then
        ctx:u():set_var("dilated_gateway_location", pos)
        ctx:run_eoc("EOC_DILATED_GATEWAY_ACTIVATE")
    end
end)

-- [Ψ]Relocation: the caster's wielded items go to an attuned destination.
cata.register_handler("mom.gateway.relocate", function(ctx)
    if ctx:u() == nil then
        return
    end
    local pos = pick_attuned(ctx, _("Item Portal: %s"), _("Teleport items to a destination."))
    if pos ~= nil then
        ctx:run_eoc("EOC_TELEPORT_RELOCATION_SEND", { gateway_target = pos })
    end
end)
