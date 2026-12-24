-- The settings menu, shown when a character starts and from the perk menu.

local vars = require("vars")

local settings = {}

-- Asks for one number: some presets, or any other through the number prompt.
local function pick_number(ctx, spec)
    local entries = {}
    for i, preset in ipairs(spec.presets) do
        entries[i] = {
            text = string.format(preset.label, preset.value),
            disabled = preset.value == spec.current and _("Current setting."),
        }
    end
    entries[#entries + 1] = { text = _("Another number…") }
    local choice = ctx:menu({ title = spec.title, entries = entries })
    if not choice then
        return nil
    end
    if spec.presets[choice] then
        return spec.presets[choice].value
    end
    local _ran, answer = ctx:run_eoc("EOC_BOMBASTIC_PERKS_ASK_NUMBER", { current = spec.current })
    local number = answer and answer.answer
    if type(number) ~= "number" or number ~= number then
        return nil
    end
    return math.floor(math.max(0, math.min(number, 1000000)))
end

local function toggle(u, key)
    vars.set(u, key, vars.get(u, key) == 0 and 1 or 0)
end

-- Every setting: its line in the menu with the current value, a description, and what
-- choosing it does.
local function rows(ctx, setup)
    local u = ctx:u()
    local list = {}
    if setup then
        local first = vars.get(u, "exp_to_perk")
        list[#list + 1] = {
            text = string.format(_("First level: %d XP"), first),
            desc = _("The experience needed for your first perk point."),
            choose = function()
                local value = pick_number(ctx, {
                    title = _("How much experience should the first level take?"),
                    current = first,
                    presets = { { label = _("Default (%d XP)"), value = 100 } },
                })
                if value then
                    vars.set(u, "exp_to_perk", value)
                end
            end,
        }
    end
    local step = vars.get(u, "exp_per_level")
    list[#list + 1] = {
        text = string.format(_("Added for each further level: %d XP"), step),
        desc = _("How much more experience each level takes than the one before.  It does not change the levels you have or the next one."),
        choose = function()
            local value = pick_number(ctx, {
                title = _("How much more experience should each level take?"),
                current = step,
                presets = {
                    { label = _("None (%d XP)"), value = 0 },
                    { label = _("Default (%d XP)"), value = 300 },
                    { label = _("Large (%d XP)"), value = 1000 },
                    { label = _("Very large (%d XP)"), value = 10000 },
                },
            })
            if value then
                vars.set(u, "exp_per_level", value)
            end
        end,
    }
    list[#list + 1] = {
        text = vars.get(u, "no_prerecs") > 0 and _("Perk requirements: off") or
            _("Perk requirements: on"),
        desc = _("Whether perks can ask for skills, stats or other perks."),
        choose = function()
            toggle(u, "no_prerecs")
        end,
    }
    local cost = vars.cost_of(u, { playstyle = true })
    local playstyle_off = vars.get(u, "no_playstyle") > 0
    list[#list + 1] = {
        text = playstyle_off and _("Playstyle perks: off") or _("Playstyle perks: on"),
        desc = _("Lifestyle perks are small bonuses.  Playstyle perks vary wildly in power, are not always balanced, and will define how your character plays."),
        choose = function()
            toggle(u, "no_playstyle")
        end,
    }
    list[#list + 1] = {
        text = string.format(n_gettext("Playstyle perk price: %d perk point",
            "Playstyle perk price: %d perk points", cost), cost),
        desc = _("What each playstyle perk costs.  Other perks cost 1 point."),
        disabled = playstyle_off and _("Playstyle perks are off."),
        choose = function()
            local value = pick_number(ctx, {
                title = _("How many perk points should a playstyle perk cost?"),
                current = cost,
                presets = { { label = _("Default (%d)"), value = 4 } },
            })
            if value then
                vars.set(u, "playstyle_cost", value - 1)
            end
        end,
    }
    list[#list + 1] = {
        text = vars.get(u, "no_notifications") > 0 and _("Open the perk menu on level up: no") or
            _("Open the perk menu on level up: yes"),
        desc = _("You can always open it from your mutations."),
        choose = function()
            toggle(u, "no_notifications")
        end,
    }
    return list
end

-- Shows the settings until the player leaves.  With `setup`, the first entry starts the mod
-- with them; returns whether the player chose it.
function settings.show(ctx, setup)
    local selected = 1
    while true do
        local list = rows(ctx, setup)
        if setup then
            table.insert(list, 1, {
                text = _("Start with these settings"),
                desc = _("You will get the \"Open Perk Menu\" trait, which shows your experience, your level and the perks on offer."),
            })
        end
        local choice = ctx:menu({
            title = setup and _("Welcome to Bombastic Perks.  Killing monsters earns experience, and each level a perk point.") or
                _("Bombastic Perks settings"),
            entries = list,
            selected = selected,
        })
        if not choice then
            return false
        end
        if not list[choice].choose then
            return true
        end
        list[choice].choose()
        selected = choice
    end
end

return settings
