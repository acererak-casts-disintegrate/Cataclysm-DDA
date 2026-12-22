-- Mind Over Matter: [Ψ]Slipstep, a short teleport that picks the safest tile it can reach.
--
-- The JSON side (powers/teleportation.json, powers/teleportation_eoc.json) handles anchors,
-- teleport locks, the carried-volume limit and the range; this script picks the tile and runs
-- EOC_TELEPORT_SLIPSTEP_JUMP to move the caster there.
--
-- Threats are the hostile creatures the caster can see within THREAT_RADIUS, nearest first, at
-- most MAX_THREATS of them.  Sight is the game's own, so an invisible or burrowed monster does not
-- count and the choice of tile cannot give it away.  For the player, hallucinations count: the
-- caster believes in them, and leaving them out would show which monsters are fake.
--
-- A landing tile is on the caster's level, within range, passable, with a floor, not deep
-- water, holding no creature and nothing the caster knows would hurt them (fields, lava, pits,
-- known traps), and either in a clear line from the caster or seen by the caster, so clairvoyance
-- adds tiles behind walls and darkness removes none.
--
-- Each tile, and the caster's own, scores:
--   +2 per tile from the nearest threat, up to 12
--   -6 per threat next to it
--   -3 per threat that can see it
--   +1 per 20% cover against each threat that can see it, up to +2, so that being hidden
--      always beats being seen behind cover
-- The caster moves to the best tile, ties broken at random, if it beats staying put; any landing
-- tile beats staying in something that hurts them.  With no threat the power does nothing; its
-- cost (see teleport_slipstep) drops to a quarter.

local THREAT_RADIUS = 20
local MAX_THREATS = 6
local MAX_RANGE = 12

local DISTANCE_WEIGHT = 2
local DISTANCE_CAP = 12
local ADJACENT_WEIGHT = -6
local SEEN_WEIGHT = -3
local COVER_PER_POINT = 20
local COVER_CAP = 2

local function key(p)
    return p.x .. "," .. p.y .. "," .. p.z
end

local function is_threat(ctx, u, here, t)
    return ctx:distance(here, t:pos()) <= THREAT_RADIUS and t:attitude_to(u) == "hostile"
        and u:sees(t)
end

-- The hostile creatures `u` can see within THREAT_RADIUS, nearest first, at most MAX_THREATS,
-- as { talker, pos } pairs; and the positions every creature in range + 1 stands on.
local function survey(ctx, u, radius)
    local here = u:pos()
    local threats = {}
    local occupied = {}
    local reach = math.max(THREAT_RADIUS, radius + 1)
    for _, t in ipairs(ctx:creatures(here, reach)) do
        local p = t:pos()
        occupied[key(p)] = true
        if #threats < MAX_THREATS and is_threat(ctx, u, here, t) then
            threats[#threats + 1] = { talker = t, pos = p }
        end
    end
    return threats, occupied
end

local function has_threat(ctx)
    local u = ctx:u()
    if u == nil then
        return false
    end
    local here = u:pos()
    for _, t in ipairs(ctx:creatures(here, THREAT_RADIUS)) do
        if is_threat(ctx, u, here, t) then
            return true
        end
    end
    return false
end

local function score(ctx, tile, threats)
    local nearest = DISTANCE_CAP
    local total = 0
    for _, threat in ipairs(threats) do
        local d = ctx:distance(tile, threat.pos)
        nearest = math.min(nearest, d)
        if d <= 1 and tile.z == threat.pos.z then
            total = total + ADJACENT_WEIGHT
        end
        if threat.talker:sees(tile) then
            local cover = ctx:cover(threat.pos, tile) / COVER_PER_POINT
            total = total + SEEN_WEIGHT + math.min(cover, COVER_CAP)
        end
    end
    return total + DISTANCE_WEIGHT * nearest
end

local function landable(ctx, u, from, tile, radius, occupied)
    if occupied[key(tile)] or ctx:distance(from, tile) > radius then
        return false
    end
    if not ctx:passable(tile) or not ctx:has_floor(tile) or ctx:has_flag(tile, "DEEP_WATER") then
        return false
    end
    if u:endangered_at(tile) then
        return false
    end
    return ctx:sees(from, tile, radius) or u:sees(tile)
end

-- The tile to move to, or nil with the reason: "no_threat" or "nowhere_better".
local function pick(ctx, u, radius)
    local here = u:pos()
    local threats, occupied = survey(ctx, u, radius)
    if #threats == 0 then
        return nil, "no_threat"
    end
    local best = u:endangered_at(here) and -math.huge or score(ctx, here, threats)
    local candidates = {}
    for dx = -radius, radius do
        for dy = -radius, radius do
            if dx ~= 0 or dy ~= 0 then
                local tile = { x = here.x + dx, y = here.y + dy, z = here.z }
                if landable(ctx, u, here, tile, radius, occupied) then
                    local s = score(ctx, tile, threats)
                    if s > best + 1e-9 then
                        best = s
                        candidates = { tile }
                    elseif #candidates > 0 and math.abs(s - best) <= 1e-9 then
                        candidates[#candidates + 1] = tile
                    end
                end
            end
        end
    end
    if #candidates == 0 then
        return nil, "nowhere_better"
    end
    return candidates[ctx:rng_int(1, #candidates)]
end

-- Cost factor for teleport_slipstep: a quarter when there is nothing to slip away from.
cata.register_query("mom.slipstep.cost_factor", function(ctx)
    return has_threat(ctx) and 1 or 0.25
end)

cata.register_handler("mom.slipstep.cast", function(ctx, args)
    local u = ctx:u()
    if u == nil then
        return
    end
    local radius = math.max(1, math.min(MAX_RANGE, math.floor((args.range or 3) + 1e-9)))
    local target, reason = pick(ctx, u, radius)
    if target ~= nil then
        ctx:run_eoc("EOC_TELEPORT_SLIPSTEP_JUMP", { slipstep_target = target })
    elseif reason == "no_threat" then
        ctx:add_msg(_("There is nothing to slip away from."), "neutral")
    else
        ctx:add_msg(_("You find nowhere safer to slip to."), "bad")
    end
    return { slipstep_result = target ~= nil and "moved" or reason }
end)
