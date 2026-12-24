-- Requirements for perks.  Each constructor returns a requirement:
--   met(ctx)   whether the character meets it
--   text(ctx)  what it asks for, in the player's language
--   always     true for one that applies even with prerequisites turned off
-- The menu shows the text of the same requirement that it checks, so they cannot disagree.

local needs = {}

local function list_of(ids)
    assert(#ids > 0, "a perk requirement needs at least one id")
    for _, id in ipairs(ids) do
        assert(type(id) == "string", "a perk requirement takes ids as strings")
    end
    return ids
end

-- "A", "A or B", "A, B or C"
local function either(names)
    if #names == 1 then
        return names[1]
    end
    local first = table.concat(names, ", ", 1, #names - 1)
    return string.format(_("%s or %s"), first, names[#names])
end

local function names_of(kind, ids)
    local names = {}
    for i, id in ipairs(ids) do
        names[i] = cata.name_of(kind, id)
    end
    return names
end

local function has_any_trait(ctx, ids)
    local u = ctx:u()
    for _, id in ipairs(ids) do
        if u:has_trait(id) then
            return true
        end
    end
    return false
end

-- A number that must reach `n`; the text shows how far the character is.
local function at_least(n, value, label)
    assert(math.type(n) == "integer", "a perk requirement needs a whole number")
    return {
        met = function(ctx)
            return value(ctx) >= n
        end,
        text = function(ctx)
            return string.format(_("%s %d (yours is %d)"), label(), n, math.max(0, value(ctx)))
        end,
    }
end

-- Any one of these traits or perks.
function needs.trait(...)
    local ids = list_of({ ... })
    return {
        met = function(ctx)
            return has_any_trait(ctx, ids)
        end,
        text = function()
            return either(names_of("trait", ids))
        end,
    }
end

-- None of these traits.
function needs.no_trait(...)
    local ids = list_of({ ... })
    return {
        met = function(ctx)
            return not has_any_trait(ctx, ids)
        end,
        text = function()
            return string.format(_("Not having %s"), either(names_of("trait", ids)))
        end,
    }
end

-- None of these perks, which must exclude this one in turn: taking it rules them out.
function needs.excludes(...)
    local ids = list_of({ ... })
    return {
        excludes = ids,
        met = function(ctx)
            return not has_any_trait(ctx, ids)
        end,
        text = function()
            return string.format(_("Cannot be combined with %s"), either(names_of("trait", ids)))
        end,
    }
end

-- The perk this one replaces.  It applies even with prerequisites turned off, since gaining
-- the better perk without it would only give the lesser one.
function needs.upgrade_of(id)
    local need = needs.trait(id)
    need.always = true
    need.upgrades = id
    return need
end

function needs.skill(id, n)
    return at_least(n, function(ctx)
        return ctx:u():skill(id)
    end, function()
        return cata.name_of("skill", id)
    end)
end

local stat_names = {
    strength = function()
        return _("strength")
    end,
    dexterity = function()
        return _("dexterity")
    end,
    intelligence = function()
        return _("intelligence")
    end,
    perception = function()
        return _("perception")
    end,
}

function needs.stat(id, n)
    assert(stat_names[id], "unknown stat in a perk requirement")
    return at_least(n, function(ctx)
        return ctx:u():stat(id)
    end, stat_names[id])
end

function needs.spell(id, n)
    return at_least(n, function(ctx)
        return ctx:u():spell_level(id)
    end, function()
        return cata.name_of("spell", id)
    end)
end

-- Any known spell, of level `n` if given.
function needs.any_spell(n)
    if n == nil then
        return {
            met = function(ctx)
                return ctx:u():highest_spell_level() >= 0
            end,
            text = function()
                return _("Knowing a spell")
            end,
        }
    end
    return at_least(n, function(ctx)
        return ctx:u():highest_spell_level()
    end, function()
        return _("A spell of level")
    end)
end

function needs.proficiency(id)
    return {
        met = function(ctx)
            return ctx:u():has_proficiency(id)
        end,
        text = function()
            return cata.name_of("proficiency", id)
        end,
    }
end

-- Any one of these requirements.
function needs.any_of(...)
    local options = { ... }
    assert(#options > 1, "needs.any_of takes two requirements or more")
    return {
        met = function(ctx)
            for _, need in ipairs(options) do
                if need.met(ctx) then
                    return true
                end
            end
            return false
        end,
        text = function(ctx)
            local texts = {}
            for i, need in ipairs(options) do
                texts[i] = need.text(ctx)
            end
            return either(texts)
        end,
    }
end

-- Anything else.  `met(ctx)` returns a boolean and `text(ctx)` the translated text.
function needs.custom(met, text)
    assert(type(met) == "function" and type(text) == "function",
        "needs.custom takes two functions")
    return { met = met, text = text }
end

-- A number that must reach `n`, shown with the character's own.  `value(ctx)` returns a whole
-- number and `label()` its translated name.
needs.at_least = at_least

return needs
