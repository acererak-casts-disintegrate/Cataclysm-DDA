-- The character variables the mod keeps, under the names the JSON menu used, so a character
-- from before the Lua menu carries on.  playstyle_cost holds one point less than the price.

local vars = {}

vars.defaults = {
    num_perks = 0,
    current_level = 0,
    available_exp = 0,
    used_exp = 0,
    exp_to_perk = 100,
    exp_per_level = 300,
    no_prerecs = 0,
    no_playstyle = 0,
    playstyle_cost = 3,
    no_notifications = 0,
}

function vars.get(u, key)
    local value = u:get_var(key)
    if type(value) ~= "number" or value ~= value or math.abs(value) > 1e9 then
        return vars.defaults[key]
    end
    return math.floor(value)
end

function vars.set(u, key, value)
    assert(vars.defaults[key], "unknown Bombastic Perks variable")
    u:set_var(key, value)
end

-- What a perk costs this character, in perk points.
function vars.cost_of(u, perk)
    if perk.playstyle then
        return math.max(0, vars.get(u, "playstyle_cost") + 1)
    end
    return 1
end

return vars
