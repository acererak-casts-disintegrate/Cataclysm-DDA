# Design - Balance principles for this fork

This page states the balance principles this fork works to. [CHANGES.md](../../CHANGES.md) records what differs from 0.I; where this page and the game data disagree, the data is the bug report and this page is the intent. Lines marked **(draft)** are inferred from the fork's changes rather than stated by the maintainer, and await confirmation.

## Summary

The fork keeps the official project's aim of **verisimilitude**: things that exist in the setting should be present, and should work about as well as their real or plausibly near-future counterparts. It parts company with 0.I on how to handle something that is strong, rare or awkward to balance. 0.I has often removed such content; this fork restores it and balances it with cost, scarcity, upkeep, noise, heat, power and risk.

The fork works to five rules:

1. **Realism is good, but gameplay comes first.** Things that work as they do in real life are welcome when that makes them rewarding to use. Realism that only adds tedium is not. A feature that serves none of the [core activities](#core-activities) below should be changed, however realistic it is.
2. **Restore before rebalance; rebalance before removal.** Content cut upstream for being too strong, too science-fictional or too hard to maintain comes back where the setting supports it (Rivtech guns, classic robots and power armour, atomic cells, CBM loot, pneumatic weapons). Removal is reserved for content that breaks the setting or the engine.
3. **Numbers come from physics and engineering.** Energy per shot, rail wear, battery capacity, power draw, heat, memory bandwidth and model pace are calculated from stated assumptions, and the assumptions are written down in CHANGES.md or the item description. Where the game's scale demands a compromise, the compromise is documented.
4. **Strong gear has running costs.** A powerful item should cost something to keep using: ammunition that is hard to make, power that needs infrastructure, heat that needs cooling, parts that wear, noise that draws hordes, or skills and tools that take time to reach.
5. **The setting is near-future.** The Cataclysm happens at some point between 2045 and 2070. The exact year is deliberately left open, so the technology base can range across that span; engineering calculations such as the railgun and coilgun maths use 2046–2066 figures. Pre-Cataclysm America had more advanced military and corporate technology than ours, and the fork leans into that.

### Core activities

These are what the game is for. New content, ports and reverts are judged by whether they give the player more to do in at least one of them:

- Exploring a dangerous, futuristic post-apocalyptic world and learning its secrets.
- Going beyond the human condition through bionics and mutation, and asking what it means to survive that way.
- Making a character of one's own and stepping into their shoes.
- Stories that emerge from chance meetings with generated people and places.
- The zen garden: rural living, homesteading and self-sufficiency.
- Building outlandish contraptions, vehicles and bases from everything in the sandbox.
- Hoarding valuables, and sorting and curating the hoard.

Complexity is not tedium in itself. Proficiencies stay, for example, because they add horizontal progression, where skills alone would only raise a number.

The rule and the list are adapted from "Realism is good, but gameplay is god" in the [README of Cataclysm 2040](https://github.com/neonspectra/Cataclysm-2040#realism-is-good-but-gameplay-is-god), another fork that restores the futuristic setting.

## The world

### Combat

Combat should feel dangerous at every stage, but a well-equipped late-game character is allowed to be powerful. A survivor in restored power armour with a railgun should beat a horde that would kill a day-one survivor; they should not be able to ignore one. Pressure comes from numbers, sustained exertion, ammunition and power supply, gear wear and noise rather than from capping the gear.

- Zombies overwhelm by numbers. Fighting a crowd taxes stamina, sleep and armour faster than fighting one zombie.
- Wounds remain serious and slow to heal, even with bionics.
- Cities cannot be cleared. Their population is too large for any one survivor.

### Sound and light

Noise is a primary balancing lever for guns, vehicles and machinery, and the fork uses it explicitly: coilguns are quieter than powder guns, railguns crack at their own loudness, compute racks and nodes make fan noise, and muzzle shunts and pulse shapers trade damage for silence. Firing a loud weapon in a populated area should always be a decision.

Darkness should stay frightening despite night vision, light sources and bionics.

### Time

- Pre-Cataclysm loot decays: food first, then medicine and fuel, then perishable materials.
- Monster evolution supplies most of the rising difficulty. It must stay slow enough that early enemies matter.
- **Skill rust is off by default.** The fork restores the world option and leaves it to the player.
- **There are no natural portal storms.** The Cataclysm's initial storms are part of the backstory; recurring storms are not a gameplay timer. Mods and the debug menu can still start one.

### Crafting, looting and machining

The early game is about looting and repurposing; the mid and late game reward building infrastructure. Unlike 0.I, the fork lets a well-equipped survivor rebuild a real industrial base, slowly.

- Everything should be lootable in the places it would really be found. Ten kitchens should not be needed to find one frying pan.
- Machine tools (lathes, mills, the hydraulic press, the baler) make real manufacturing possible: brass and steel casings, coilgun slugs, darts and rail cores, case-drawing dies. Each step has a skill, a proficiency, a tool, power draw and waste stock, so the route is long but genuine.
- 3D printers and computer-aided work are accelerators, not shortcuts: they cut time and waste, and still need the materials, power and skill.
- Recipes whose computing share an AI model can speed up are marked `ai_assist`; models refuse restricted work as their real counterparts would, so weapons work needs an unfiltered or lab model.

### Power and electricity

Energy is a currency in its own right. Battery capacity, power draw and duty cycle are set from real figures (see [batteries_and_electricity.md](batteries_and_electricity.md)):

- Energy weapons draw what the physics needs, at stated efficiencies: a railgun shot is kilojoules to hundreds of kilojoules, and a UPS or vehicle battery empties accordingly.
- High-power equipment (compute nodes, GPU rigs, uncapped nodes) needs grid-scale supply, cooling and often a basement.
- Atomic cells exist, sized to the energy-density limits 0.I applies to its heavy atomic cell. They are rare and leak radiation when damaged.
- Wind turbines, solar and minireactors are the late-game routes to sustained power.

### NPCs and factions

- Some advanced work should need more than one pair of hands, or a faction's services.
- Not every faction offers everything, and siding with one closes doors with another.
- Hostile NPCs should circumvent static defences as a real person would.

The fork's faction changes, chiefly the Exodii, are in [lore-factions.md](lore-factions.md).

### Monsters

Avoid an arms race of bigger numbers. New monsters should add mechanics (teleporting, hiding in shadows, reviving others, using doors and tools) rather than more armour and hit points. Where the fork rebalances monsters, such as Aftershock's robots, it is to keep them matched to the weapons they will face.

## Gameplay elements

### Melee

Melee is the cheap, silent, always-available option, and the fallback when caught out. It should rarely be the best way to fight, and never sufficient for the whole game.

1. Unarmed is a challenge mode, not balanced against armed combat.
2. Improvised weapons (sticks, crude spears) are a stopgap.
3. Repurposed tools and survivor-made equivalents are a dependable middle tier.
4. Purpose-built weapons (swords, robust spears, polearms, axes) top the tier list.

Reach weapons are better than non-reach weapons except in cramped spaces, and the game does not pretend otherwise. Hybrid tools such as the shothammers and the RM124 breaching ram blur melee and firearms: they pay for their burst damage with strength requirements, stamina cost per volley and slow reloads.

### Guns

Guns dominate because they are effective. A shotgun should outclass a longsword in close quarters.

- Entry is gated by finding guns, magazines and ammunition. Civilian guns outnumber military ones.
- Unlike 0.I, the fork lets a survivor make ammunition from scratch: brass recovered by melting, casings turned or drawn, steel cases drawn from sheet, and bootleg or printed caseless rounds. Survivor-made ammunition is slower to produce and slightly worse than factory ammunition, with documented penalties to damage, spread, fouling and extraction.
- Guns are balanced chiefly by **noise**, ammunition supply, magazine count, weight and maintenance (fouling, faults, rail wear, overheating), not by weakening their stats.
- Brand names are shown by default.

#### Energy and electromagnetic weapons

Coilguns, railguns, lasers and plasma weapons are in, with the costs their physics implies:

- **Coilguns** are quiet and need no powder, but draw UPS power, overheat under automatic fire and fire only ferromagnetic projectiles. Makeshift ones melt their coils and can be rewound.
- **Railguns** hit hard but draw large amounts of energy, tire the arms with heavy recoil and wear their rails with every shot. Military rails last thousands of shots; survivor-built bare copper rails last tens to hundreds.
- **Smartguns** halve or nearly remove dispersion through guidance electronics, at extra power and heat per shot.

#### Enemies using guns

Instant unwarned death is not fun, however realistic. Any gun-armed threat should be signposted.

- World-spawning unintelligent monsters should not carry guns. "Stupid" enemies with guns belong in special locations with warnings or layouts that show them first.
- Turrets and robots, including the restored copbots, riotbots and laser turrets, should only be instantly hostile in clearly restricted areas. Elsewhere they warn first.
- Gun-armed world spawns should be intelligent NPCs who prefer an ambush or a robbery to a sniper shot from outside the reality bubble.

### Armour

Armour trades protection, coverage, breathability and encumbrance.

- Layer more-covering, less-protective lower layers under less-covering, more-protective upper ones. All armour has gaps.
- Modern armour is designed to be discarded when damaged; attrition is a balancing factor.
- Special damage types (electric, acid, fire, gas) erode armour's value; full protection against one should cost breadth against others.
- **Power armour is back.** The classic combat, field and heavy combat exoskeletons sit beside 0.I's modular exoskeletons. They are rare, need power, and are balanced by availability and upkeep.

See [ARMOR_BALANCE_AND_DESIGN.md](ARMOR_BALANCE_AND_DESIGN.md) for the numbers.

### Bionics

**(draft)** Bionics are loot again, as in 0.F: found in labs, clinics, caches and bionic zombies, and installed with autodocs found in doctor's offices, bionic basements and bunker medical bays. Their balance is installation risk, power supply, slot and heat limits, and finding the right CBM, not a faction gatekeeper. Implant heating limits are taken from tissue-heating figures, which is why the inference coprocessors sit against the back and not in the eyes.

### Vehicles

Vehicles are among the most powerful tools in the game.

- Roads into and out of cities are gridlocked; driving through a city should be next to impossible.
- Pre-Cataclysm vehicles crumple; repairs never restore factory condition.
- Off-road travel suffers with wheel load; a heavy home-built vehicle bogs down in mud.
- Fuel and batteries age. Wood gas, biodiesel, solar and the restored minireactor (and atomic sports car) are the replacements, each with its own costs.

### AI and computing

The fork's AI is the realistic, LLM-based software the public had before the Cataclysm. Its balance follows real hardware:

- A model's usefulness scales with its pace, set by the memory bandwidth of the machine running it, and its accuracy, set by its size and specialism.
- Models know nothing after the Cataclysm, so they guess at its new conditions.
- Every model except the unfiltered and lab models refuses weapons, explosives, drugs and offensive hacking, as real commercial models would.
- Bigger machines cost power, heat and space in proportion.

Sentient predictive AI exists in the setting but is not available to the player; see Hub 01 and Balthazar in [lore-factions.md](lore-factions.md).
