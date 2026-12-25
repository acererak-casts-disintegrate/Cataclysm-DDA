-- Perks for the Bombastic Perks menu; nothing without that mod.
cata.on_loaded(function()
    local bombastic = cata.get_service("bombastic.perks")
    if not bombastic then
        return
    end
    local needs = bombastic.needs

    local rows = {
        {
            "perk_money_maker_merc",
            needs.custom(function(ctx)
                local wave = ctx:get_global("wave_number")
                return type(wave) == "number" and wave >= 1
            end, function()
                return _("Having completed a wave")
            end),
        },
        { "perk_slice&dice" },
        { "perk_bash&mash" },
        { "perk_knifey" },
        {
            "perk_melee_master",
            needs.trait("perk_slice&dice"),
            needs.trait("perk_bash&mash"),
            needs.trait("perk_knifey"),
        },
        { "perk_gymrat_king", needs.skill("swimming", 5), needs.trait("perk_gymrat") },
        { "perk_extra_life" },
        { "perk_mysterious_stranger" },
    }
    for _, row in ipairs(rows) do
        bombastic.register({ id = row[1], page = "lifestyle", needs = { table.unpack(row, 2) } })
    end
end)
