#pragma once
#ifndef CATA_SRC_CRAFTING_H
#define CATA_SRC_CRAFTING_H

#include <list>

class Character;
class item;
class item_components;
template <typename E> struct enum_traits;

enum class craft_flags : int {
    none = 0,
    start_only = 1, // Only require 5% (plus remainder) of tool charges
};

template<>
struct enum_traits<craft_flags> {
    static constexpr bool is_flag_enum = true;
};

// removes any (removable) ammo from the item and stores it in the
// players inventory.
void remove_ammo( item &dis_item, Character &p );
// same as above but for each item in the list
void remove_ammo( std::list<item> &dis_items, Character &p );

void drop_or_handle( const item &newit, Character &p );

/**
 * Moves the electronic files held by the e-devices in @p sources onto @p target, as far as the
 * free space in its E_FILE_STORAGE pocket allows.  As when moving files by hand, a copyable file
 * @p target already holds is dropped as a duplicate, and recipe catalogues and photo albums merge
 * into those already on @p target.  Files that do not fit stay on their source device.
 * @return the number of files left on @p sources.
 */
int move_efiles_onto( item &target, item_components &sources );
#endif // CATA_SRC_CRAFTING_H
