---
name: cdda-json
description: Cataclysm-DDA 0.I-custom JSON content and modding conventions, active fork mods, Generic Guns compatibility, formatting, and validation. Use when editing files under data/json/ or data/mods/.
---

# Cataclysm-DDA JSON & Modding (`0.I-custom`)

## 1. Data layout & fork-specific mods

- **Core game data:** `data/json/` (~48 MB) and `data/core/`.
- **In-repo mods:** `data/mods/` (~49 MB). Key mods actively maintained in this fork (see `CHANGES.md`):
  - `Aftershock` (`--mods=aftershock`): Earth-setting version carried over from 0.H, converted to 0.I; includes the makeshift/military coilgun family. (`aftershock_exoplanet` is obsolete.)
  - `Cataclysm++` (`--mods=Cata++`): imported and converted to 0.I; see `data/mods/Cataclysm++/UPSTREAM.md`.
  - `Arcana` (`--mods=Arcana`): imported and converted to 0.I; see `data/mods/Arcana/UPSTREAM.md`.
  - `3D_Printing` (`--mods=3d_printing`): Bright Nights' 3D printers & carbon fiber gear rewritten for 0.I; see `data/mods/3D_Printing/UPSTREAM.md`. Tested alongside `aftershock`.
  - Other CI-tested mods: `Magiclysm`, `MindOverMatter`, `Xedra_Evolved`, `package_bionic_professions`.
- **Obsolete / removed in this fork:** Do not add natural portal-storm hooks (`Personal_Portal_Storms` is obsolete) or Exodii castle/NPC/trade content (Exodii are reduced to rare crashed-pod sites).

## 2. 0.I format pitfalls

- **0.I vs. 0.J/experimental:** Do not copy fields from upstream `master`/0.J without checking how `src/` deserializes that type in this repo.
- **`extend` / `delete` in `copy-from`:** Verify that extending an `item_group`, `monster_faction`, or `flags` list preserves base entries/flags rather than replacing them (several fork fixes in `CHANGES.md` addressed silent replacements).
- **Generic Guns compatibility:** When adding guns, ammo, magazines, or ammo-holding gear in core or mods (`Cataclysm++`, `Arcana`, `3D_Printing`, `Aftershock`), check `data/mods/Generic_Guns/` and run `tools/json_tools/generic_guns_validator.py`.
- **Classic Zombies blacklisting:** Sci-fi/energy/coilgun items should match the existing blacklist conventions in `data/mods/classic_zombies/` when applicable.

## 3. Formatting & validation

Format **only** the JSON files you touched (avoid running `style-all-json-parallel` unnecessarily during iteration):

```bash
# Build the formatter once if missing:
make tools/format/json_formatter.cgi RELEASE=1

# Format specific files:
tools/format/json_formatter.cgi path/to/file1.json path/to/file2.json

# Validate syntax across the repo:
python3 build-scripts/validate_json.py
```

Run domain validators when relevant:
```bash
tools/dialogue_validator.py data/json/npcs/* data/json/npcs/*/* data/json/npcs/*/*/*
tools/json_tools/generic_guns_validator.py
tools/json_tools/gun_variant_validator.py -v -cin data/json
```

Verify data loads in-engine (fast smoke check):
```bash
./tests/cata_test '[force_load_game]' --mods=<mod_id> --user-dir=/tmp/mod_load_check
```

## 4. Text changes & British English

If you added or changed player-facing American English strings (`name`, `description`, dialogue, messages), regenerate `lang/po/en_GB.po` using the `en-gb-localization` skill.
