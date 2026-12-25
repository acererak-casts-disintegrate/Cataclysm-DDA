-- Bombastic Perks: the perk list, the perk menu and levelling.
--
-- registry.lua holds the perks and publishes the "bombastic.perks" service that other mods
-- add theirs through; needs.lua builds their requirements; perks.lua lists this mod's own
-- perks; menu.lua shows them and spends the points; settings.lua holds the settings menu.
require("registry")
require("perks")
require("menu")
