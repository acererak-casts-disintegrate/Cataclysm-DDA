-- Registry of modifiers to the channeling success formula, open to any mod.
-- psionic_power_success_formula_base_calc() in jmath.json adds the sum to effective skill.

-- Never changed in place: each change builds a new list, so an evaluation keeps the list it
-- started with even if a modifier registers or removes one.
local MODIFIERS = {}

local function check_id(id)
    assert(type(id) == "string" and id ~= "", "success modifier id must be a non-empty string")
end

local function find(id)
    for i = 1, #MODIFIERS do
        if MODIFIERS[i].id == id then
            return i
        end
    end
    return nil
end

local function remove(modifier)
    local kept = {}
    for i = 1, #MODIFIERS do
        if MODIFIERS[i] ~= modifier then
            kept[#kept + 1] = MODIFIERS[i]
        end
    end
    MODIFIERS = kept
end

local service = {}

-- Registers fn(ctx, spell_id), which returns the points to add to effective skill, or nil for
-- none. Registering an id again replaces its modifier.
function service.register(id, fn)
    check_id(id)
    assert(type(fn) == "function", "success modifier must be a function")
    local index = find(id) or #MODIFIERS + 1
    local changed = table.move(MODIFIERS, 1, #MODIFIERS, 1, {})
    changed[index] = { id = id, fn = fn }
    MODIFIERS = changed
end

function service.unregister(id)
    check_id(id)
    local index = find(id)
    if index then
        remove(MODIFIERS[index])
    end
    return index ~= nil
end

cata.register_service("mom.success_modifiers", service)

local function is_finite(value)
    return type(value) == "number" and value - value == 0
end

-- Pure query: the sum of every registered modifier. The spell menu evaluates it for each known
-- power, so a modifier that fails is dropped after one report until the game data reloads.
cata.register_query("mom.success_modifier", function(ctx, spell_id)
    local modifiers = MODIFIERS
    local total = 0
    for i = 1, #modifiers do
        local modifier = modifiers[i]
        local ok, value = pcall(modifier.fn, ctx, spell_id)
        if not ok or (value ~= nil and not is_finite(value)) then
            -- Drop it before building the message, which can fail too.
            remove(modifier)
            if ok then
                value = "expected a finite number or nil, got "
                    .. (type(value) == "number" and tostring(value) or type(value))
            end
            error("success modifier '" .. modifier.id .. "' failed and is now off: "
                .. tostring(value), 0)
        end
        total = total + (value or 0)
    end
    return total
end)
