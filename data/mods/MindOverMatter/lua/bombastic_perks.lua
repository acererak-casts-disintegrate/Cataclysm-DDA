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
