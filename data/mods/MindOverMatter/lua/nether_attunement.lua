-- Mind Over Matter: Nether Attunement consequence dispatcher and power scaling.
-- Replaces the 31 recursive EOC_*_CHECK_* wrappers and the 2x14-case power-scaling
-- switch table while keeping every leaf gameplay effect in JSON EoCs.

local function clamp(val, lo, hi)
    if val < lo then
        return lo
    elseif val > hi then
        return hi
    end
    return val
end

local function eval_bands(drain, bands)
    local total = 0
    for i = 1, #bands do
        local b = bands[i]
        local raw
        if b.sub ~= nil then
            raw = (drain - b.sub) * (b.mul or 1)
        else
            raw = drain * (b.mul or 1) - (b.offset or 0)
        end
        total = total + clamp(raw, 0, b.cap)
    end
    return total
end

local function torrential_influence(u, drain)
    if not u:has_trait("PSI_TORRENTIAL_CHANNELING_active") then
        return 0
    end
    return clamp(drain / 2, 0, 50)
        + clamp(drain - 100, 0, 100)
        + clamp((drain - 200) * 2, 0, 100)
end

-- Exact step table from EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST.
local POWER_SCALING_BANDS = {
    { min_drain = 0,   normal = 0.75, torrential = 1.00 },
    { min_drain = 15,  normal = 1.00, torrential = 1.15 },
    { min_drain = 35,  normal = 1.04, torrential = 1.30 },
    { min_drain = 55,  normal = 1.08, torrential = 1.45 },
    { min_drain = 75,  normal = 1.13, torrential = 1.60 },
    { min_drain = 95,  normal = 1.19, torrential = 1.80 },
    { min_drain = 115, normal = 1.26, torrential = 2.00 },
    { min_drain = 135, normal = 1.35, torrential = 2.25 },
    { min_drain = 155, normal = 1.45, torrential = 2.60 },
    { min_drain = 175, normal = 1.60, torrential = 3.00 },
    { min_drain = 195, normal = 1.80, torrential = 3.50 },
    { min_drain = 215, normal = 2.10, torrential = 4.00 },
    { min_drain = 235, normal = 3.00, torrential = 4.80 },
    { min_drain = 245, normal = 4.00, torrential = 6.50 },
}

local function compute_power_scaling(ctx)
    local u = ctx:u()
    if not u then
        return 1.0
    end
    if u:has_effect("effect_noetic_resilience") or u:has_flag("PSI_NETHER_GOVERNOR") then
        return 1.05
    end
    local drain = u:vitamin("vitamin_psionic_drain")
    local torrential = u:has_trait("PSI_TORRENTIAL_CHANNELING_active")
    local chosen = POWER_SCALING_BANDS[1]
    for i = 1, #POWER_SCALING_BANDS do
        local band = POWER_SCALING_BANDS[i]
        if drain >= band.min_drain then
            chosen = band
        end
    end
    return torrential and chosen.torrential or chosen.normal
end

-- All 31 weighted Nether Attunement consequences.
-- Each entry specifies its exact eligibility, weight, severity (for interceptors),
-- piecewise-linear chance formula out of 1000, and leaf JSON EoC.
local CONSEQUENCES = {
    {
        id = "headache",
        weight = 12,
        severity = "moderate",
        min_drain = 15,
        base = 5,
        torrential_influence = false,
        bands = {
            { sub = 60,  mul = 1,   cap = 100 },
            { sub = 160, mul = 2.5, cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_HEADACHE",
    },
    {
        id = "extra_attunement",
        weight = 9,
        severity = "minor",
        min_drain = 15,
        base = 20,
        bands = {
            { sub = 75,    mul = 1, cap = 75 },
            { offset = 150, mul = 2, cap = 145 },
            { offset = 225, mul = 3, cap = 75 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_EXTRA_ATTUNEMENT",
    },
    {
        id = "cold_wind",
        weight = 6,
        severity = "minor",
        min_drain = 15,
        base = 30,
        bands = {
            { sub = 50,  mul = 1,   cap = 80 },
            { sub = 130, mul = 2.5, cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_COLD_WIND",
    },
    {
        id = "health_change",
        weight = 6,
        severity = nil,
        min_drain = 25,
        base = 15,
        bands = {
            { sub = 70,  mul = 1, cap = 50 },
            { sub = 120, mul = 2, cap = 310 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_HEALTH_CHANGE",
    },
    {
        id = "vomit",
        weight = 9,
        severity = "minor",
        min_drain = 50,
        base = 20,
        bands = {
            { sub = 80,  mul = 1.25, cap = 87.5 },
            { sub = 150, mul = 2.5,  cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_VOMIT",
    },
    {
        id = "nosebleed",
        weight = 12,
        severity = "minor",
        min_drain = 25,
        base = 10,
        bands = {
            { sub = 60,  mul = 1.25, cap = 112.5 },
            { sub = 150, mul = 2.5,  cap = 372.5 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_NOSEBLEED",
    },
    {
        id = "stamina_loss",
        weight = 8,
        severity = "minor",
        min_drain = 50,
        base = 20,
        bands = {
            { sub = 100, mul = 1, cap = 60 },
            { sub = 160, mul = 2, cap = 80 },
            { sub = 200, mul = 3, cap = 150 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_STAMINA_LOSS",
    },
    {
        id = "power_surge",
        weight = 5,
        severity = nil,
        min_drain = 85,
        allow_torrential = true,
        base = 15,
        bands = {
            { sub = 120, mul = 2,   cap = 120 },
            { sub = 180, mul = 3.5, cap = 250 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_POWER_SURGE",
    },
    {
        id = "sleepiness",
        weight = 5,
        severity = "minor",
        min_drain = 70,
        base = 20,
        bands = {
            { offset = 125, mul = 1.5, cap = 75 },
            { sub = 175,    mul = 4.5, cap = 225 },
            { sub = 225,    mul = 6.5, cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_SLEEPINESS",
    },
    {
        id = "attunement_raising_effect",
        weight = 9,
        severity = "moderate",
        min_drain = 70,
        base = 30,
        bands = {
            { sub = 90,  mul = 1.5, cap = 127.5 },
            { sub = 175, mul = 3,   cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_ATTUNEMENT_RAISING_EFFECT",
    },
    {
        id = "feedback",
        weight = 9,
        severity = "moderate",
        min_drain = 100,
        base = 30,
        bands = {
            { sub = 135, mul = 1.5, cap = 60 },
            { sub = 175, mul = 2.5, cap = 87.5 },
            { sub = 210, mul = 5,   cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_FEEDBACK",
    },
    {
        id = "observed",
        weight = 6,
        severity = "moderate",
        min_drain = 75,
        allow_torrential = true,
        forbid_extended = true,
        base = 20,
        bands = {
            { sub = 130, mul = 1.5, cap = 90 },
            { sub = 190, mul = 3,   cap = 250 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_OBSERVED",
    },
    {
        id = "teleportation_incorporeality",
        weight = 4,
        severity = "moderate",
        min_drain = 85,
        spells = { teleport_ephemeral_walk = true },
        base = 40,
        bands = {
            { sub = 125, mul = 1.5, cap = 75 },
            { sub = 175, mul = 3,   cap = 180 },
            { sub = 235, mul = 5,   cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_TELEPORTATION_INCORPOREALITY",
    },
    {
        id = "teleport_lock",
        weight = 5,
        severity = "moderate",
        min_drain = 85,
        school = "TELEPORTER",
        base = 20,
        bands = {
            { sub = 120, mul = 1.5, cap = 105 },
            { sub = 190, mul = 3.5, cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_TELEPORT_LOCK",
    },
    {
        id = "biokin_metabolic_inversion",
        weight = 5,
        severity = "moderate",
        min_drain = 85,
        school = "BIOKINETIC",
        base = 10,
        bands = {
            { sub = 120, mul = 1,   cap = 70 },
            { sub = 190, mul = 2.5, cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_BIOKIN_METABOLIC_INVERSION",
    },
    {
        id = "electrokinetic_power_drain",
        weight = 5,
        severity = "moderate",
        min_drain = 85,
        school = "ELECTROKINETIC",
        base = 10,
        bands = {
            { sub = 120, mul = 1,   cap = 70 },
            { sub = 190, mul = 3.5, cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_ELECTROKINETIC_POWER_DRAIN",
    },
    {
        id = "weakness",
        weight = 5,
        severity = "minor",
        min_drain = 100,
        base = 20,
        bands = {
            { sub = 150, mul = 2, cap = 140 },
            { sub = 220, mul = 5, cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_WEAKNESS",
    },
    {
        id = "pyrokinetic_fog",
        weight = 4,
        severity = "minor",
        min_drain = 85,
        school = "PYROKINETIC",
        base = 10,
        bands = {
            { sub = 120, mul = 1,   cap = 70 },
            { sub = 190, mul = 2.5, cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_PYROKINETIC_FOG",
    },
    {
        id = "extra_kcal",
        weight = 6,
        severity = "minor",
        min_drain = 110,
        base = 40,
        bands = {
            { sub = 150, mul = 2, cap = 60 },
            { sub = 180, mul = 4, cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_EXTRA_KCAL",
    },
    {
        id = "attenuation",
        weight = 8,
        severity = "moderate",
        min_drain = 125,
        allow_torrential = true,
        base = 40,
        bands = {
            { sub = 160, mul = 1.5, cap = 75 },
            { sub = 210, mul = 3.5, cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_ATTENUATION",
    },
    {
        id = "breathing",
        weight = 5,
        severity = "minor",
        min_drain = 100,
        base = 30,
        bands = {
            { sub = 150, mul = 1.5, cap = 105 },
            { sub = 220, mul = 4,   cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_BREATHING",
    },
    {
        id = "hallucinations",
        weight = 3,
        severity = "moderate",
        min_drain = 125,
        base = 10,
        bands = {
            { sub = 160, mul = 1,   cap = 50 },
            { sub = 210, mul = 3.5, cap = 160 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_HALLUCINATIONS",
    },
    {
        id = "force_wave",
        weight = 5,
        severity = "moderate",
        min_drain = 125,
        school = "TELEKINETIC",
        base = 30,
        bands = {
            { offset = 160, mul = 1.5, cap = 67.5 },
            { sub = 205,    mul = 4.5, cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_FORCE_WAVE",
    },
    {
        id = "teleport_misjump",
        weight = 4,
        severity = "severe",
        min_drain = 150,
        spells = {
            teleport_blink = true,
            teleport_phase = true,
            teleport_transpose = true,
            teleport_slipstep = true,
            teleport_farstep = true,
            teleport_loci_technique = true,
            teleport_gateway = true,
            teleport_dilated_gateway = true,
        },
        base = 30,
        bands = {
            { sub = 190, mul = 2, cap = 60 },
            { sub = 220, mul = 4, cap = 375 },
        },
        pre_roll_eoc = "EOC_NETHER_CONSEQUENCE_TELEPORT_MISJUMP_PRE_ROLL",
        effect_eoc = "EOC_NETHER_CONSEQUENCE_TELEPORT_MISJUMP",
    },
    {
        id = "photokin_emp",
        weight = 3,
        severity = "severe",
        min_drain = 160,
        school = "PHOTOKINETIC",
        base = 20,
        bands = {
            { sub = 195, mul = 2.5, cap = 87.5 },
            { sub = 230, mul = 4,   cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_PHOTOKIN_EMP",
    },
    {
        id = "nether_lightning",
        weight = 3,
        severity = "severe",
        min_drain = 175,
        allow_torrential = true,
        base = 30,
        bands = {
            { sub = 200, mul = 2,   cap = 50 },
            { sub = 225, mul = 4.5, cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_NETHER_LIGHTNING",
    },
    {
        id = "temporary_tear_in_reality",
        weight = 2,
        severity = "severe",
        min_drain = 175,
        allow_torrential = true,
        base = 20,
        bands = {
            { sub = 200, mul = 1, cap = 25 },
            { sub = 225, mul = 2, cap = 375 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_TEMPORARY_TEAR_IN_REALITY",
    },
    {
        id = "no_psionics",
        weight = 3,
        severity = "severe",
        min_drain = 150,
        base = 20,
        bands = {
            { offset = 200, mul = 1.5, cap = 37.5 },
            { sub = 225,    mul = 5,   cap = 300 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_NO_PSIONICS",
    },
    {
        id = "summon_hounds",
        weight = 2,
        severity = "severe",
        min_drain = 200,
        require_any_effect = { "psi_nether_attention", "effect_nether_attunement_raiser" },
        base = 30,
        bands = {
            { sub = 200, mul = 1, cap = 50 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_SUMMON_HOUNDS",
    },
    {
        id = "mutation",
        weight = 2,
        severity = "severe",
        min_drain = 235,
        base = 30,
        bands = {
            { sub = 235, mul = 2, cap = 30 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_MUTATION",
    },
    {
        id = "rift",
        weight = 1,
        severity = "severe",
        min_drain = 235,
        require_any_effect = { "psi_nether_attention", "effect_nether_attunement_raiser" },
        base = 20,
        bands = {
            { sub = 235, mul = 1, cap = 15 },
        },
        effect_eoc = "EOC_NETHER_CONSEQUENCE_RIFT",
    },
}

local CONSEQUENCES_BY_ID = {}
for i = 1, #CONSEQUENCES do
    CONSEQUENCES_BY_ID[CONSEQUENCES[i].id] = CONSEQUENCES[i]
end

-- Registered consequence interceptors: { id, priority, fn(ctx, entry) -> bool }.
local INTERCEPTORS = {}

local function is_eligible(ctx, entry)
    local u = ctx:u()
    if not u then
        return false
    end
    local drain = u:vitamin("vitamin_psionic_drain")
    local drain_ok = drain >= (entry.min_drain or 0)
    if entry.allow_torrential then
        drain_ok = drain_ok or u:has_trait("PSI_TORRENTIAL_CHANNELING_active")
    end
    if not drain_ok then
        return false
    end
    if entry.forbid_extended and u:has_trait("PSI_EXTENDED_CHANNELING_active") then
        return false
    end
    if entry.school ~= nil and ctx:get_context("school") ~= entry.school then
        return false
    end
    if entry.spells ~= nil then
        local sp = ctx:get_context("spell")
        if not sp or not entry.spells[sp] then
            return false
        end
    end
    if entry.require_any_effect ~= nil then
        local has_one = false
        for i = 1, #entry.require_any_effect do
            if u:has_effect(entry.require_any_effect[i]) then
                has_one = true
                break
            end
        end
        if not has_one then
            return false
        end
    end
    return true
end

local function compute_chance(ctx, entry)
    local u = ctx:u()
    if not u then
        return 0
    end
    local drain = u:vitamin("vitamin_psionic_drain")
    local diff = tonumber(u:get_var("latest_channeled_power_difficulty")) or 0
    local chance = eval_bands(drain, entry.bands) + (diff * diff) + (entry.base or 0)
    if entry.torrential_influence ~= false then
        chance = chance + torrential_influence(u, drain)
    end
    return chance
end

local function execute_entry(ctx, entry)
    if entry.pre_roll_eoc then
        ctx:run_eoc(entry.pre_roll_eoc)
    end
    local chance = compute_chance(ctx, entry)
    if not ctx:x_in_y(chance, 1000) then
        return { consequence = entry.id, triggered = 0, intercepted = 0 }
    end
    for i = 1, #INTERCEPTORS do
        if INTERCEPTORS[i].fn(ctx, entry) then
            return { consequence = entry.id, triggered = 1, intercepted = 1 }
        end
    end
    ctx:run_eoc(entry.effect_eoc)
    return { consequence = entry.id, triggered = 1, intercepted = 0 }
end

local service = {}

function service.register_interceptor(id, priority, fn)
    assert(type(id) == "string" and id ~= "", "interceptor id must be a non-empty string")
    assert(type(priority) == "number", "interceptor priority must be a number")
    assert(type(fn) == "function", "interceptor handler must be a function")
    for i = 1, #INTERCEPTORS do
        if INTERCEPTORS[i].id == id then
            INTERCEPTORS[i].priority = priority
            INTERCEPTORS[i].fn = fn
            table.sort(INTERCEPTORS, function(a, b)
                if a.priority ~= b.priority then
                    return a.priority < b.priority
                end
                return a.id < b.id
            end)
            return
        end
    end
    INTERCEPTORS[#INTERCEPTORS + 1] = { id = id, priority = priority, fn = fn }
    table.sort(INTERCEPTORS, function(a, b)
        if a.priority ~= b.priority then
            return a.priority < b.priority
        end
        return a.id < b.id
    end)
end

function service.unregister_interceptor(id)
    for i = 1, #INTERCEPTORS do
        if INTERCEPTORS[i].id == id then
            table.remove(INTERCEPTORS, i)
            return true
        end
    end
    return false
end

function service.register_consequence(entry)
    assert(type(entry) == "table" and type(entry.id) == "string" and entry.id ~= "",
        "consequence entry requires a non-empty string id")
    local existing = CONSEQUENCES_BY_ID[entry.id]
    if existing then
        for i = 1, #CONSEQUENCES do
            if CONSEQUENCES[i].id == entry.id then
                CONSEQUENCES[i] = entry
                break
            end
        end
    else
        CONSEQUENCES[#CONSEQUENCES + 1] = entry
    end
    CONSEQUENCES_BY_ID[entry.id] = entry
end

function service.get_consequence(id)
    return CONSEQUENCES_BY_ID[id]
end

service.is_eligible = is_eligible
service.compute_chance = compute_chance

cata.register_service("mom.nether_attunement", service)

-- Pure query: power scaling multiplier (replaces 2x14-case EoC switch table).
cata.register_query("mom.nether_power_scaling", compute_power_scaling)

-- Pure query: returns the out-of-1000 chance for a consequence id, or -1 if ineligible.
cata.register_query("mom.nether_attunement.chance", function(ctx, id)
    local entry = CONSEQUENCES_BY_ID[id]
    if not entry or not is_eligible(ctx, entry) then
        return -1
    end
    return compute_chance(ctx, entry)
end)

-- Pure query: true if at least one consequence is eligible for the current actor.
cata.register_query("mom.nether_attunement.has_eligible", function(ctx)
    for i = 1, #CONSEQUENCES do
        if is_eligible(ctx, CONSEQUENCES[i]) then
            return true
        end
    end
    return false
end)

-- Action handler: O(N) weighted selection over eligible consequences (zero recursion).
cata.register_handler("mom.nether_attunement.roll_consequence", function(ctx)
    local eligible = {}
    local total_weight = 0
    for i = 1, #CONSEQUENCES do
        local entry = CONSEQUENCES[i]
        if is_eligible(ctx, entry) and (entry.weight or 0) > 0 then
            eligible[#eligible + 1] = entry
            total_weight = total_weight + entry.weight
        end
    end
    if total_weight <= 0 then
        return { triggered = 0, intercepted = 0 }
    end

    local roll = ctx:rng_int(1, total_weight)
    local acc = 0
    local chosen = eligible[#eligible]
    for i = 1, #eligible do
        acc = acc + eligible[i].weight
        if roll <= acc then
            chosen = eligible[i]
            break
        end
    end
    return execute_entry(ctx, chosen)
end)

-- Action handler: check and run a specific consequence by args.id.
cata.register_handler("mom.nether_attunement.check_consequence", function(ctx, args)
    local id = args and args.id
    local entry = id and CONSEQUENCES_BY_ID[id]
    if not entry or not is_eligible(ctx, entry) then
        return { triggered = 0, intercepted = 0 }
    end
    return execute_entry(ctx, entry)
end)

return service
