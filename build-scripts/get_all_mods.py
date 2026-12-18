#!/usr/bin/env python3

# The goal of this script is to print out sets of mods for testing.  Each line
# of output is a comma-separated list of mods.  Together the lines should cover
# all in-repo mods, in as few lines as possible.  Each line must contain only
# mods which are mutually compatible.

import argparse
import glob
import json
import os
import sys

parser = argparse.ArgumentParser(
    description='Print mutually-compatible mod sets for CI testing.')
parser.add_argument(
    '--skip-lua', action='store_true',
    help='Exclude mods that need lua_scripts (and transitive dependents).')
parser.add_argument(
    '--requires-lua', metavar='MODS',
    help='Exit 0 if any comma-separated mod (or its transitive dependency) '
         'needs lua_scripts, otherwise exit 1.')
args = parser.parse_args()

mods_this_time = []

exclusions = [
    # Tuple of (mod_id, mod_id) - these two mods will be incompatible
    # Note that mod_id is case sensitive
]


def compatible_with(mod, existing_mods):
    if mod in total_conversions and total_conversions & set(existing_mods):
        return False
    for entry in existing_mods:
        if mod in all_mod_conflicts[entry] or entry in all_mod_conflicts[mod]:
            return False
    for entry in exclusions:
        if entry[0] == mod and entry[1] in existing_mods:
            return False
        if entry[1] == mod and entry[0] in existing_mods:
            return False
    return True


def add_mods(mods):
    for mod in mods:
        if mod not in all_mod_dependencies:
            # Either an invalid mod id, or blacklisted.
            return False
    for mod in mods:
        if mod in mods_this_time:
            continue
        if not compatible_with(mod, mods_this_time):
            return False
        if add_mods(all_mod_dependencies[mod]):
            mods_this_time.append(mod)
        else:
            return False
    return True


def print_modlist(modlist, master_list):
    print(','.join(modlist))
    master_list -= set(modlist)
    modlist.clear()


all_mod_dependencies = {}
all_mod_conflicts = {}
total_conversions = set()
obsolete_mods = set()
lua_mods = set()

for info in glob.glob('data/mods/*/modinfo.json'):
    with open(info, encoding='utf-8') as f:
        mod_info = json.load(f)
    for e in mod_info:
        if (e["type"] == "MOD_INFO"):
            ident = e["id"]
            if ("obsolete" in e and e["obsolete"]):
                obsolete_mods.add(ident)
                continue
            all_mod_dependencies[ident] = e.get("dependencies", [])
            all_mod_conflicts[ident] = e.get("conflicts", [])
            # lua_optional mods load without their scripts when CATA_LUA=0.
            if e.get("lua_scripts") and not e.get("lua_optional"):
                lua_mods.add(ident)
            if e["category"] == "total_conversion":
                total_conversions.add(ident)

# Propagate Lua requirement to any mod that transitively depends on a Lua mod.
changed = True
while changed:
    changed = False
    for ident, deps in all_mod_dependencies.items():
        if ident not in lua_mods and any(dep in lua_mods for dep in deps):
            lua_mods.add(ident)
            changed = True

if args.requires_lua is not None:
    requested = [m.strip() for m in args.requires_lua.split(',') if m.strip()]
    sys.exit(0 if any(m in lua_mods for m in requested) else 1)

skipped_mods = set(obsolete_mods)
if args.skip_lua:
    skipped_mods |= lua_mods
    for ident in lua_mods:
        all_mod_dependencies.pop(ident, None)
        all_mod_conflicts.pop(ident, None)
        total_conversions.discard(ident)

for r, d, f in os.walk('data/mods'):
    if 'mod_interactions' not in d:
        continue
    if 'modinfo.json' not in f:
        continue
    ident = ""
    info_path = os.path.join(r, 'modinfo.json')
    with open(info_path, encoding='utf-8') as fh:
        mod_info = json.load(fh)
    for e in mod_info:
        if (e["type"] == "MOD_INFO" and
                ("obsolete" not in e or not e["obsolete"])):
            ident = e["id"]
    if ident == "" or ident in skipped_mods:
        continue
    add_mods([ident])
    for mod in os.scandir(os.path.join(r, 'mod_interactions')):
        if not mod.is_dir():
            continue
        interaction_mods = [m for m in os.path.basename(mod.path).split(',')
                            if m]
        if not interaction_mods or any(m in skipped_mods
                                       for m in interaction_mods):
            continue
        for m in interaction_mods:
            if m not in mods_this_time:
                mods_this_time.append(m)
    print(','.join(mods_this_time))
    mods_this_time.clear()

mods_remaining = set(all_mod_dependencies)

print_modlist(mods_this_time, mods_remaining)

while mods_remaining:
    for mod in mods_remaining:
        if mod not in mods_this_time:
            add_mods([mod])
    if not mods_remaining & set(mods_this_time):
        raise RuntimeError(
            'mods remain ({}) but none could be added'.format(mods_remaining))
    print_modlist(mods_this_time, mods_remaining)
