-- Perks for the Bombastic Perks menu; nothing without that mod.  Each class sees its own.
cata.on_loaded(function()
    local bombastic = cata.get_service("bombastic.perks")
    if not bombastic then
        return
    end
    for _, class in ipairs({
        "ANIMIST", "MAGUS", "STORMSHAPER", "KELVINIST", "EARTHSHAPER", "TECHNOMANCER", "DRUID",
        "BIOMANCER",
    }) do
        bombastic.register({
            id = "perk_caster_level_up_" .. string.lower(class),
            page = "lifestyle",
            visible = function(ctx)
                return ctx:u():has_trait(class)
            end,
        })
    end
end)
