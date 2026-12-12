#include <string>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_helpers.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "ret_val.h"
#include "type_id.h"
#include "units.h"

// Aftershock's plasma brand: a melee weapon that burns its own hydrogen and holds a UPS draw
// for its field coils at the same time (SUSTAINED_UPS_DRAW).
// Every test returns early when Aftershock is not loaded.

static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_heat( "heat" );

static const itype_id itype_UPS_off( "UPS_off" );
static const itype_id itype_afs_20g_plasma( "afs_20g_plasma" );
static const itype_id itype_afs_plasma_brand_gas_off( "afs_plasma_brand_gas_off" );
static const itype_id itype_afs_plasma_brand_gas_on( "afs_plasma_brand_gas_on" );
static const itype_id itype_afs_plasma_brand_off( "afs_plasma_brand_off" );
static const itype_id itype_afs_plasma_brand_on( "afs_plasma_brand_on" );
static const itype_id itype_afs_shydrogen( "afs_shydrogen" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_heavy_plus_battery_cell( "heavy_plus_battery_cell" );
static const itype_id itype_hydrogen( "hydrogen" );

static void give_ups( avatar &you )
{
    item ups( itype_UPS_off );
    item cell( itype_heavy_plus_battery_cell );
    cell.ammo_set( cell.ammo_default() );
    REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    you.i_add( ups );
    REQUIRE( units::to_kilojoule( you.available_ups() ) == 503 );
}

static item_location wield_solid_brand( avatar &you )
{
    item brand( itype_afs_plasma_brand_off );
    item cell( itype_afs_20g_plasma );
    cell.ammo_set( itype_afs_shydrogen, 20 );
    REQUIRE( brand.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( you.wield( brand ) );
    return you.get_wielded_item();
}

static item_location wield_gas_brand( avatar &you )
{
    item brand( itype_afs_plasma_brand_gas_off );
    brand.ammo_set( itype_hydrogen, 12 );
    REQUIRE( brand.ammo_remaining() == 12 );
    REQUIRE( you.wield( brand ) );
    return you.get_wielded_item();
}

static void ignite( avatar &you )
{
    item_location brand = you.get_wielded_item();
    brand->type->invoke( &you, *brand, you.pos_bub() );
}

static void run_for( avatar &you, int seconds )
{
    map &here = get_map();
    for( int i = 0; i < seconds; ++i ) {
        calendar::turn += 1_seconds;
        you.process_items( &here );
    }
}

static void setup( avatar &you )
{
    clear_map();
    clear_avatar();
    // Start on a turn the hydrogen tick lands on, so the counts below are exact
    calendar::turn = calendar::turn_zero;
    you.worn.wear_item( you, item( itype_debug_backpack ), false, false );
}

TEST_CASE( "plasma_brand_burns_hydrogen_and_ups_together", "[plasma_brand][active_item]" )
{
    if( !itype_afs_plasma_brand_off.is_valid() ) {
        return;
    }
    avatar &you = get_avatar();
    setup( you );
    give_ups( you );
    wield_solid_brand( you );

    ignite( you );
    REQUIRE( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_on );
    REQUIRE( you.get_wielded_item()->active );
    // Igniting costs neither hydrogen nor UPS power
    CHECK( you.get_wielded_item()->ammo_remaining() == 20 );
    CHECK( units::to_kilojoule( you.available_ups() ) == 503 );

    // 10 kW for 40 s is 400 kJ, and one gram of hydrogen every 40 turns
    run_for( you, 40 );
    CHECK( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_on );
    CHECK( units::to_kilojoule( you.available_ups() ) == 103 );
    CHECK( you.get_wielded_item()->ammo_remaining() == 19 );

    // 103 kJ lasts ten more seconds; on the eleventh the coils lose power and the column collapses
    run_for( you, 11 );
    CHECK( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_off );
    CHECK_FALSE( you.get_wielded_item()->active );
    CHECK( units::to_kilojoule( you.available_ups() ) == 3 );
    // The hydrogen left in the cell is kept
    CHECK( you.get_wielded_item()->ammo_remaining() == 19 );
}

TEST_CASE( "plasma_brand_shuts_off_when_hydrogen_runs_out", "[plasma_brand][active_item]" )
{
    if( !itype_afs_plasma_brand_off.is_valid() ) {
        return;
    }
    avatar &you = get_avatar();
    setup( you );
    give_ups( you );
    item brand( itype_afs_plasma_brand_off );
    item cell( itype_afs_20g_plasma );
    cell.ammo_set( itype_afs_shydrogen, 1 );
    REQUIRE( brand.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( you.wield( brand ) );

    ignite( you );
    REQUIRE( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_on );
    run_for( you, 41 );
    CHECK( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_off );
    CHECK( you.get_wielded_item()->ammo_remaining() == 0 );
    // The UPS was not drawn on once the hydrogen was gone
    CHECK( units::to_kilojoule( you.available_ups() ) == 503 - 400 );
}

TEST_CASE( "plasma_brand_will_not_burn_without_a_ups", "[plasma_brand][active_item]" )
{
    if( !itype_afs_plasma_brand_off.is_valid() ) {
        return;
    }
    avatar &you = get_avatar();
    setup( you );
    wield_solid_brand( you );
    REQUIRE( units::to_kilojoule( you.available_ups() ) == 0 );

    ignite( you );
    REQUIRE( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_on );
    run_for( you, 1 );
    CHECK( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_off );
    CHECK( you.get_wielded_item()->ammo_remaining() == 20 );
}

TEST_CASE( "plasma_brand_goes_out_when_nobody_holds_it", "[plasma_brand][active_item]" )
{
    if( !itype_afs_plasma_brand_off.is_valid() ) {
        return;
    }
    avatar &you = get_avatar();
    setup( you );
    give_ups( you );
    wield_solid_brand( you );
    ignite( you );
    item lit = *you.get_wielded_item();
    REQUIRE( lit.typeId() == itype_afs_plasma_brand_on );

    calendar::turn += 1_seconds;
    lit.process( get_map(), nullptr, you.pos_bub() );
    CHECK( lit.typeId() == itype_afs_plasma_brand_off );
    CHECK_FALSE( lit.active );
}

TEST_CASE( "plasma_brand_column_damage_applies_once_lit", "[plasma_brand][enchantments]" )
{
    if( !itype_afs_plasma_brand_off.is_valid() ) {
        return;
    }
    avatar &you = get_avatar();
    setup( you );
    give_ups( you );
    wield_solid_brand( you );
    you.recalculate_enchantment_cache();
    CHECK( you.enchantment_cache->modify_melee_damage( damage_heat, 0 ) == Approx( 0 ) );
    CHECK( you.enchantment_cache->modify_melee_damage( damage_cut, 0 ) == Approx( 0 ) );

    // Lit in the hand, with no other change to the inventory
    ignite( you );
    you.recalculate_enchantment_cache();
    CHECK( you.enchantment_cache->modify_melee_damage( damage_heat, 0 ) == Approx( 40 ) );
    CHECK( you.enchantment_cache->modify_melee_damage( damage_cut, 0 ) == Approx( 20 ) );

    // And gone again once it is shut off
    ignite( you );
    REQUIRE( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_off );
    you.recalculate_enchantment_cache();
    CHECK( you.enchantment_cache->modify_melee_damage( damage_heat, 0 ) == Approx( 0 ) );
}

TEST_CASE( "gas_fed_plasma_brand_runs_at_half_power", "[plasma_brand][active_item]" )
{
    if( !itype_afs_plasma_brand_gas_off.is_valid() ) {
        return;
    }
    avatar &you = get_avatar();
    setup( you );
    give_ups( you );
    wield_gas_brand( you );

    ignite( you );
    REQUIRE( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_gas_on );
    you.recalculate_enchantment_cache();
    CHECK( you.enchantment_cache->modify_melee_damage( damage_heat, 0 ) == Approx( 25 ) );
    CHECK( you.enchantment_cache->modify_melee_damage( damage_cut, 0 ) == Approx( 12 ) );

    // 5 kW for 80 s is 400 kJ, and one gram of hydrogen gas every 80 turns
    run_for( you, 80 );
    CHECK( you.get_wielded_item()->typeId() == itype_afs_plasma_brand_gas_on );
    CHECK( units::to_kilojoule( you.available_ups() ) == 103 );
    CHECK( you.get_wielded_item()->ammo_remaining() == 11 );
}
