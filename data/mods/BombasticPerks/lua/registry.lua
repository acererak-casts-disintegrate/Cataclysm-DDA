-- The perks on offer.  Other mods add theirs through the "bombastic.perks" service; see
-- docs/expanding_with_mods.md.

local needs = require("needs")

local registry = {}

-- In the order the menu shows them.  A page whose perks are all hidden or taken is left out.
local pages = {}
local pages_by_id = {}
local perks = {}
local perks_by_id = {}
-- The perk that replaces another, by the lesser perk's id.
local upgrades = {}

-- add_page{ id =, name = function() return _("...") end }
function registry.add_page(spec)
    assert(type(spec.id) == "string", "a perk page needs an id")
    assert(type(spec.name) == "function", "a perk page needs a name function")
    assert(not pages_by_id[spec.id], "perk page added twice: " .. spec.id)
    local page = { id = spec.id, name = spec.name }
    pages[#pages + 1] = page
    pages_by_id[page.id] = page
end

-- register{ id = trait id, page = page id, playstyle = false, needs = { ... }, visible = fn }
function registry.register(spec)
    local id = spec.id
    assert(type(id) == "string", "a perk needs the id of its trait")
    assert(not perks_by_id[id], "perk registered twice: " .. id)
    assert(pages_by_id[spec.page], "perk " .. id .. " is on an unknown page")
    assert(spec.visible == nil or type(spec.visible) == "function",
        "perk " .. id .. " needs a function for visible")
    local perk = {
        id = id,
        page = spec.page,
        playstyle = spec.playstyle == true,
        visible = spec.visible,
        needs = spec.needs or {},
    }
    for _, need in ipairs(perk.needs) do
        assert(type(need) == "table" and need.met and need.text,
            "perk " .. id .. " has a requirement not made by needs")
        if need.upgrades then
            upgrades[need.upgrades] = id
        end
    end
    perks[#perks + 1] = perk
    perks_by_id[id] = perk
end

function registry.pages()
    return pages
end

function registry.perks()
    return perks
end

function registry.upgrade_from(id)
    return upgrades[id]
end

registry.needs = needs

cata.register_service("bombastic.perks", {
    add_page = registry.add_page,
    register = registry.register,
    needs = needs,
})

return registry
