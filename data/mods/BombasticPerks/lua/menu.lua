-- The perk menu, buying perks, and gaining levels.
-- Loops that translate text name their index `_i`, since `_` would hide the translator.

local registry = require("registry")
local settings = require("settings")
local vars = require("vars")

-- However much experience one kill gives; the rest counts from the next kill.
local MAX_LEVELS_AT_ONCE = 100

local function good(text)
    return "<color_light_green>" .. text .. "</color>"
end

local function bad(text)
    return "<color_light_red>" .. text .. "</color>"
end

-- Whether to list the perk at all.
local function on_offer(ctx, perk)
    local u = ctx:u()
    if u:has_trait(perk.id) then
        return false
    end
    local better = registry.upgrade_from(perk.id)
    if better and u:has_trait(better) then
        return false
    end
    if perk.playstyle and vars.get(u, "no_playstyle") > 0 then
        return false
    end
    return perk.visible == nil or perk.visible(ctx) == true
end

-- Whether the character meets the perk's requirements, and their lines for the description.
local function check_needs(ctx, perk)
    local waived = vars.get(ctx:u(), "no_prerecs") > 0
    local met = true
    local lines = {}
    for _, need in ipairs(perk.needs) do
        if need.always or not waived then
            local ok = need.met(ctx) == true
            met = met and ok
            lines[#lines + 1] = (ok and good or bad)("- " .. need.text(ctx))
        end
    end
    return met, lines
end

local function describe(perk, lines)
    local desc = cata.description_of("trait", perk.id)
    if #lines > 0 then
        desc = desc .. "\n\n" .. _("Requirements:") .. "\n" .. table.concat(lines, "\n")
    end
    return desc
end

-- The perks of a page that are on offer: those the character can take first, in the order
-- they were registered.
local function offers(ctx, page_id)
    local u = ctx:u()
    local points = vars.get(u, "num_perks")
    local open, locked = {}, {}
    for _i, perk in ipairs(registry.perks()) do
        if perk.page == page_id and on_offer(ctx, perk) then
            local met, lines = check_needs(ctx, perk)
            local cost = vars.cost_of(u, perk)
            local reason = false
            if not met then
                reason = _("You do not meet the requirements.")
            elseif points < cost then
                reason = string.format(n_gettext("It costs %d perk point and you have %d.",
                    "It costs %d perk points and you have %d.", cost), cost, points)
            end
            local list = reason and locked or open
            list[#list + 1] = {
                text = cata.name_of("trait", perk.id),
                desc = describe(perk, lines),
                disabled = reason,
                perk = perk,
                cost = cost,
            }
        end
    end
    local available = #open
    table.move(locked, 1, #locked, available + 1, open)
    return open, available
end

local function status(ctx)
    local u = ctx:u()
    local points = vars.get(u, "num_perks")
    return string.format(_("Level %d"), vars.get(u, "current_level")) .. "\n" ..
        string.format(n_gettext("%d perk point to spend", "%d perk points to spend", points), points) ..
        "\n" .. string.format(_("Experience: %d of %d for the next level"),
            vars.get(u, "available_exp"), vars.get(u, "exp_to_perk"))
end

-- Asks once more, since a perk cannot be given back, then gives the perk and takes its price.
local function buy(ctx, offer)
    local u = ctx:u()
    local choice = ctx:menu({
        title = string.format(n_gettext("Take %s for %d perk point?", "Take %s for %d perk points?",
            offer.cost), offer.text, offer.cost),
        entries = {
            { text = _("Take the perk"), desc = offer.desc },
            { text = _("Go back"), desc = offer.desc },
        },
    })
    if choice ~= 1 then
        return
    end
    ctx:run_eoc("EOC_BOMBASTIC_PERKS_GRANT", { perk = offer.perk.id })
    if u:has_trait(offer.perk.id) then
        vars.set(u, "num_perks", vars.get(u, "num_perks") - offer.cost)
    else
        ctx:add_msg(string.format(_("Something about you keeps you from gaining %s.  You keep your perk points."),
            offer.text), "bad")
    end
end

local function page_menu(ctx, page)
    local selected = 1
    while true do
        local entries = offers(ctx, page.id)
        if #entries == 0 then
            return
        end
        local choice = ctx:menu({
            title = page.name() .. "\n" .. status(ctx),
            entries = entries,
            selected = selected,
        })
        if not choice then
            return
        end
        buy(ctx, entries[choice])
        selected = choice
    end
end

-- The perks the character has.  Choosing one does nothing.
local function owned_menu(ctx, owned)
    while ctx:menu({ title = _("Your perks"), entries = owned }) do
    end
end

local function owned_perks(ctx)
    local u = ctx:u()
    local owned = {}
    for _, perk in ipairs(registry.perks()) do
        if u:has_trait(perk.id) then
            owned[#owned + 1] = {
                text = cata.name_of("trait", perk.id),
                desc = cata.description_of("trait", perk.id),
            }
        end
    end
    return owned
end

local function open_menu(ctx)
    local selected = 1
    while true do
        local entries, actions = {}, {}
        for _i, page in ipairs(registry.pages()) do
            local list, available = offers(ctx, page.id)
            if #list > 0 then
                entries[#entries + 1] = {
                    text = string.format("%s (%d/%d)", page.name(), available, #list),
                    desc = string.format(_("You can take %d of these %d perks now."), available, #list),
                }
                actions[#entries] = function()
                    page_menu(ctx, page)
                end
            end
        end
        local owned = owned_perks(ctx)
        if #owned > 0 then
            entries[#entries + 1] = { text = string.format("%s (%d)", _("Your perks"), #owned) }
            actions[#entries] = function()
                owned_menu(ctx, owned)
            end
        end
        entries[#entries + 1] = { text = _("Settings") }
        actions[#entries] = function()
            settings.show(ctx, false)
        end
        local choice = ctx:menu({
            title = _("Bombastic Perks") .. "\n" .. status(ctx),
            entries = entries,
            selected = selected,
        })
        if not choice then
            return
        end
        actions[choice]()
        selected = choice
    end
end

cata.register_handler("bombastic.open_menu", open_menu)

-- The first settings menu.  Leaving it without starting brings it back in 30 seconds.
cata.register_handler("bombastic.setup", function(ctx)
    local u = ctx:u()
    for key, value in pairs(vars.defaults) do
        if u:get_var(key) == nil then
            vars.set(u, key, value)
        end
    end
    if settings.show(ctx, true) then
        ctx:run_eoc("EOC_BOMBASTIC_PERKS_GIVE_MENU")
    else
        ctx:add_msg(_("Bombastic Perks is not set up yet.  Its settings will open again in 30 seconds."), "info")
        ctx:queue_eoc("EOC_bombastic_perks_try_configure", 30)
    end
end)

-- After each kill: turns the experience gained into levels and perk points.
cata.register_handler("bombastic.gain_levels", function(ctx)
    local u = ctx:u()
    local available = vars.get(u, "available_exp")
    local used = vars.get(u, "used_exp")
    local cost = vars.get(u, "exp_to_perk")
    local step = vars.get(u, "exp_per_level")
    local gained = 0
    while available > 0 and available >= cost and gained < MAX_LEVELS_AT_ONCE do
        available = available - cost
        used = used + cost
        cost = cost + step
        gained = gained + 1
        if cost <= 0 then
            -- Free levels: one for each kill.
            break
        end
    end
    if gained == 0 then
        return
    end
    vars.set(u, "available_exp", available)
    vars.set(u, "used_exp", used)
    vars.set(u, "exp_to_perk", cost)
    vars.set(u, "current_level", vars.get(u, "current_level") + gained)
    vars.set(u, "num_perks", vars.get(u, "num_perks") + gained)
    ctx:add_msg(string.format(n_gettext("You reach level %d and gain %d perk point.",
        "You reach level %d and gain %d perk points.", gained),
        vars.get(u, "current_level"), gained), "good")
    -- The menu opens after the turn, not in the middle of the kill, and once for several
    -- kills together.
    if vars.get(u, "no_notifications") == 0 and u:get_var("perk_menu_queued") ~= 1 then
        u:set_var("perk_menu_queued", 1)
        ctx:queue_eoc("EOC_BOMBASTIC_PERKS_LEVEL_UP_MENU", 1)
    end
end)

cata.register_handler("bombastic.level_up_menu", function(ctx)
    ctx:u():set_var("perk_menu_queued", nil)
    open_menu(ctx)
end)
