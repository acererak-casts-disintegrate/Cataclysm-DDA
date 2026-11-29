---
name: en-gb-localization
description: Regenerate and maintain the British English (en_GB) gettext catalogue in lang/en_GB/ and lang/po/en_GB.po. Use whenever player-facing English text changes or when updating British spelling/vocabulary rules.
---

# British English (`en_GB`) Localization

The game's source text is American English. British English is a generated gettext catalogue at `lang/po/en_GB.po`, produced from `lang/en_GB/` rules by `lang/en_GB/make_en_GB_po.py`. See `lang/en_GB/README.md` for full background.

## Key files (all small and safe to read)

- `lang/en_GB/spelling.tsv` — `american<TAB>british` *-ise* spelling pairs (no Oxford *-ize*).
- `lang/en_GB/vocabulary.tsv` — unambiguous word/phrase swaps (`american<TAB>british`; longer phrases win). Avoid words that collide with another in-game item (e.g., `flashlight` stays `flashlight` because burning torches exist).
- `lang/en_GB/keep.txt` — exact phrases/proper nouns left untouched (e.g., `Department of Defense`, `pH meter`).
- `lang/en_GB/make_en_GB_po.py` — generator script (preserves `<tags>`, `%s`/`%1$d`, `{braced}` placeholders, and capitalization).

## Rules

- **Never hand-edit `lang/po/en_GB.po`** — regeneration overwrites it.
- **Never grep or read `lang/po/`** — it contains 695 MB of translations. Only run the scripts below and inspect `git diff --stat lang/po/en_GB.po` (or bounded `git diff lang/po/en_GB.po | head -n 100`).

## Prerequisites

Requires `gettext` and Python 3 with `polib==1.2.0` (matching `.github/workflows/en_GB.yml`):
```bash
sudo apt-get install -y gettext
pip install polib==1.2.0
```

## Regenerating and checking

From the repository root:

```bash
# Full rebuild: extracts lang/po/cataclysm-dda.pot and regenerates lang/po/en_GB.po
lang/update_en_GB.sh

# Check whether lang/po/en_GB.po is up to date (after lang/update_pot.sh has run)
lang/en_GB/make_en_GB_po.py --check

# Re-convert from an existing .pot template without re-extracting strings
lang/en_GB/make_en_GB_po.py
```

Commit the regenerated `lang/po/en_GB.po` alongside changes to player-facing text or `lang/en_GB/*` lists.
