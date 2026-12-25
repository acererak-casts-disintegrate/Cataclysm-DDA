-- Success modifiers for the perks in mod_interactions/bombastic_perks. Without Bombastic Perks
-- nobody has the traits, so they add nothing.

local success = cata.get_service("mom.success_modifiers")

local CLEAR_MINDED_BONUS = 6

-- Clear-Minded Channeling: easier channeling with no maintained powers, or with no pain.
success.register("mom.perk_clear_minded_channeling", function(ctx)
    local u = ctx:u()
    if not u or not u:has_trait("perk_clear_minded_channeling") then
        return nil
    end
    if u:vitamin("vitamin_maintained_powers") <= 0 or u:pain() <= 0 then
        return CLEAR_MINDED_BONUS
    end
    return nil
end)

-- The psionic page of the Bombastic Perks menu.
cata.on_loaded(function()
    local bombastic = cata.get_service("bombastic.perks")
    if not bombastic then
        return
    end
    local needs = bombastic.needs

    local paths = {
        "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC",
        "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC",
    }
    local function levels(ctx, ...)
        local sum = 0
        for _, path in ipairs({ ... }) do
            sum = sum + ctx:u():spell_level_sum(path)
        end
        return sum
    end

    bombastic.add_page({
        id = "psionic",
        name = function()
            return _("Psionic perks")
        end,
    })

    local function add(id, playstyle, ...)
        bombastic.register({ id = id, page = "psionic", playstyle = playstyle, needs = { ... } })
    end
    add("perk_clear_minded_channeling", false,
        needs.proficiency("prof_concentration_basic"), needs.no_trait("CONCENTRATION_BAD"))
    add("perk_concussive_blasts", false, needs.any_of(
        needs.spell("telekinetic_hammer", 1), needs.spell("telekinetic_explosion", 1)))
    add("perk_efficient_slumber", false, needs.any_of(
        needs.spell("biokin_metabolism_enhance", 6), needs.spell("vita_sleeping_trance", 5)))
    add("perk_grace_under_pain", false, needs.any_of(
        needs.spell("biokin_overcome_pain", 5), needs.spell("electrokinetic_reduce_pain", 6),
        needs.spell("telepathic_morale", 8)))
    add("perk_in_the_zone", false, needs.at_least(40, function(ctx)
        local best = 0
        for _, path in ipairs(paths) do
            best = math.max(best, levels(ctx, path))
        end
        return best
    end, function()
        return _("Total power levels in a single psionic path:")
    end))
    add("perk_mastery_of_form", false, needs.at_least(100, function(ctx)
        return levels(ctx, "BIOKINETIC", "VITAKINETIC")
    end, function()
        return _("Total power levels in Biokinesis and Vitakinesis:")
    end))
    add("MOM_PSYCHIC_VAMPIRE", false, needs.trait("TELEPATH", "VITAKINETIC"))
    add("PYROMANIA", false, needs.at_least(30, function(ctx)
        return levels(ctx, "PYROKINETIC")
    end, function()
        return _("Total power levels in Pyrokinesis:")
    end))
    add("perk_wary_sleeper", false, needs.spell("clair_danger_sense", 5))
    add("perk_burning_bright", true, needs.trait("PSI_TORRENTIAL_CHANNELING"))
    local any_path = needs.trait(table.unpack(paths))
    add("perk_phoenix_rising", true, needs.custom(any_path.met, function()
        return _("Having psionic powers")
    end))
end)
