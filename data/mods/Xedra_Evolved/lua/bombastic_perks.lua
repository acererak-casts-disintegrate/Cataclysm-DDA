-- Perks for the Bombastic Perks menu; nothing without that mod.
cata.on_loaded(function()
    local bombastic = cata.get_service("bombastic.perks")
    if not bombastic then
        return
    end

    -- Each step of the alchemy perks shows once the one before it is known.
    local function after(id, recipe)
        return function(ctx)
            local u = ctx:u()
            return u:has_trait(id) and (recipe == nil or u:knows_recipe(recipe))
        end
    end

    for _, row in ipairs({
        { "perk_ALCHEMY1" },
        { "perk_ALCHEMY2", after("perk_ALCHEMY1") },
        { "perk_ALCHEMY3", after("perk_ALCHEMY2") },
        { "perk_ALCHEMY3_COLD_IRON", after("perk_ALCHEMY3", "cold_iron_ingot") },
        { "perk_ALCHEMY4", after("perk_ALCHEMY3") },
        { "perk_ALCHEMY5", after("perk_ALCHEMY4") },
        { "perk_LOW_INT_MANA" },
    }) do
        bombastic.register({ id = row[1], page = "lifestyle", visible = row[2] })
    end
    bombastic.register({ id = "perk_xe_vampire_killer", page = "playstyle", playstyle = true })
end)
