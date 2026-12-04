#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "character_attire.h"
#include "coordinates.h"
#include "damage.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "map.h"
#include "map_helpers.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "point.h"
#include "ret_val.h"
#include "type_id.h"
#include "units.h"

static const fault_id fault_gun_rails_burnt_out( "fault_gun_rails_burnt_out" );
static const fault_id fault_gun_rails_pitted( "fault_gun_rails_pitted" );

static const itype_id itype_12mm( "12mm" );
static const itype_id itype_UPS_off( "UPS_off" );
static const itype_id itype_afs_rail_amr( "afs_rail_amr" );
static const itype_id itype_afs_rail_cannon( "afs_rail_cannon" );
static const itype_id itype_afs_rail_carbine( "afs_rail_carbine" );
static const itype_id itype_afs_rail_carbine_makeshift( "afs_rail_carbine_makeshift" );
static const itype_id itype_afs_rail_handcannon( "afs_rail_handcannon" );
static const itype_id itype_afs_rail_muzzle_shunt( "afs_rail_muzzle_shunt" );
static const itype_id itype_afs_rail_penetrator( "afs_rail_penetrator" );
static const itype_id itype_afs_rail_pistol( "afs_rail_pistol" );
static const itype_id itype_afs_rail_stub_rebar( "afs_rail_stub_rebar" );
static const itype_id itype_afs_rail_stub_steel( "afs_rail_stub_steel" );
static const itype_id itype_afs_rebar_rifle( "afs_rebar_rifle" );
static const itype_id itype_coilgun( "coilgun" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_heavy_plus_battery_cell( "heavy_plus_battery_cell" );
static const itype_id itype_heavy_rail_rifle( "heavy_rail_rifle" );
static const itype_id itype_hk_g80( "hk_g80" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_test_rail_insert( "test_rail_insert" );
static const itype_id itype_test_railgun( "test_railgun" );

// The test railgun wears its rails out in 10 shots
static constexpr int test_rail_life = 10;

static float total_damage( const item &gun )
{
    return gun.gun_damage( false ).total_damage();
}

TEST_CASE( "railgun_rails_pit_at_half_wear_and_burn_out_at_full_wear", "[gun][rail_wear]" )
{
    clear_avatar();
    Character &shooter = get_player_character();
    item gun( itype_test_railgun );
    REQUIRE( gun.type->gun->rail_life == test_rail_life );
    REQUIRE( gun.gun_rail_wear() == 0.0 );
    const int fresh_dispersion = gun.gun_dispersion( false, false );
    const float fresh_damage = total_damage( gun );
    REQUIRE( fresh_dispersion > 0 );
    REQUIRE( fresh_damage > 0.0f );

    for( int i = 0; i < 4; ++i ) {
        shooter.handle_rail_wear( gun );
    }
    CHECK( gun.gun_rail_wear() == Approx( 0.4 ) );
    CHECK_FALSE( gun.has_fault( fault_gun_rails_pitted ) );

    shooter.handle_rail_wear( gun );
    CHECK( gun.gun_rail_wear() == Approx( 0.5 ) );
    CHECK( gun.has_fault( fault_gun_rails_pitted ) );
    CHECK_FALSE( gun.has_fault_flag( "RUINED_GUN" ) );
    // Half-worn rails spread shots half as much again and lose a tenth of their damage
    CHECK( gun.gun_dispersion( false, false ) == Approx( fresh_dispersion * 1.5 ).margin( 1 ) );
    CHECK( total_damage( gun ) == Approx( fresh_damage * 0.9f ) );

    for( int i = 0; i < 4; ++i ) {
        shooter.handle_rail_wear( gun );
    }
    CHECK_FALSE( gun.has_fault_flag( "RUINED_GUN" ) );
    shooter.handle_rail_wear( gun );
    CHECK( gun.gun_rail_wear() == Approx( 1.0 ) );
    CHECK( gun.has_fault( fault_gun_rails_burnt_out ) );
    CHECK( gun.has_fault_flag( "RUINED_GUN" ) );

    // Burnt-out rails wear no further
    shooter.handle_rail_wear( gun );
    CHECK( gun.gun_rail_wear() == Approx( 1.0 ) );
}

TEST_CASE( "rail_inserts_slow_rail_wear", "[gun][gunmod][rail_wear]" )
{
    clear_avatar();
    Character &shooter = get_player_character();
    item gun( itype_test_railgun );
    REQUIRE( gun.put_in( item( itype_test_rail_insert ), pocket_type::MOD ).success() );
    CHECK( gun.gun_rail_wear_multiplier() == Approx( 0.5 ) );

    for( int i = 0; i < test_rail_life; ++i ) {
        shooter.handle_rail_wear( gun );
    }
    CHECK( gun.gun_rail_wear() == Approx( 0.5 ) );
    CHECK( gun.has_fault( fault_gun_rails_pitted ) );
    CHECK_FALSE( gun.has_fault_flag( "RUINED_GUN" ) );
}

TEST_CASE( "guns_without_rails_do_not_wear", "[gun][rail_wear]" )
{
    clear_avatar();
    Character &shooter = get_player_character();
    item gun( itype_coilgun );
    REQUIRE( gun.type->gun->rail_life == 0 );
    shooter.handle_rail_wear( gun );
    CHECK( gun.gun_rail_wear() == 0.0 );
    CHECK( gun.faults.empty() );
}

TEST_CASE( "the_g80_railgun_has_rails_that_wear", "[gun][rail_wear]" )
{
    clear_avatar();
    Character &shooter = get_player_character();
    item gun( itype_hk_g80 );
    const int rail_life = gun.type->gun->rail_life;
    REQUIRE( rail_life > 0 );
    int shots = 0;
    while( !gun.has_fault( fault_gun_rails_pitted ) && shots < rail_life ) {
        shooter.handle_rail_wear( gun );
        ++shots;
    }
    CHECK( shots == Approx( rail_life / 2.0 ).margin( 1 ) );
    while( !gun.has_fault_flag( "RUINED_GUN" ) && shots < rail_life * 2 ) {
        shooter.handle_rail_wear( gun );
        ++shots;
    }
    CHECK( shots == Approx( rail_life ).margin( 1 ) );
    CHECK( gun.has_fault( fault_gun_rails_burnt_out ) );
}

TEST_CASE( "firing_a_railgun_wears_its_rails_and_heavy_recoil_tires_the_arms", "[gun][rail_wear]" )
{
    clear_map();
    clear_avatar();
    map &here = get_map();
    avatar &shooter = get_avatar();
    shooter.str_max = 10;
    shooter.reset_stats();

    shooter.worn.wear_item( shooter, item( itype_debug_backpack ), false, false );
    item ups( itype_UPS_off );
    item cell( itype_heavy_plus_battery_cell );
    cell.ammo_set( cell.ammo_default() );
    REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    shooter.i_add( ups );

    item railgun( itype_test_railgun );
    REQUIRE( shooter.wield( railgun ) );
    item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    REQUIRE( gun->get_min_str() > 0 );
    item_location nails = shooter.i_add( item( itype_nail, calendar::turn, 5 ) );
    REQUIRE( nails );
    REQUIRE( gun->reload( shooter, nails, 5 ) );

    const int stamina_before = shooter.get_stamina();
    const tripoint_bub_ms target = shooter.pos_bub() + tripoint_rel_ms( 5, 0, 0 );
    REQUIRE( shooter.fire_gun( here, target, 1, *gun ) == 1 );
    CHECK( gun->gun_rail_wear() == Approx( 1.0 / test_rail_life ) );
    CHECK( shooter.get_stamina() < stamina_before );
}

// The damage, armour penetration, energy and noise Aftershock's railguns were designed with
TEST_CASE( "aftershock_railguns_match_their_design", "[gun][rail_wear]" )
{
    if( !itype_afs_rail_handcannon.is_valid() ) {
        return; // Aftershock is not loaded
    }
    struct railgun_design {
        itype_id gun;
        itype_id ammo;
        float damage;
        float pen;
        units::energy drain;
        int noise;
    };
    const std::vector<railgun_design> designs = {
        { itype_hk_g80, itype_12mm, 50, 40, 21_kJ, 24 },
        { itype_afs_rail_pistol, itype_12mm, 29, 23, 6700_J, 24 },
        { itype_afs_rail_carbine, itype_12mm, 45, 37, 16600_J, 24 },
        { itype_afs_rail_carbine_makeshift, itype_12mm, 37, 30, 30_kJ, 50 },
        { itype_afs_rail_handcannon, itype_afs_rail_stub_rebar, 67, 33, 188_kJ, 80 },
        { itype_afs_rail_handcannon, itype_afs_rail_stub_steel, 67, 48, 188_kJ, 80 },
        { itype_afs_rail_amr, itype_afs_rail_penetrator, 189, 70, 294_kJ, 24 },
        { itype_afs_rail_cannon, itype_afs_rail_penetrator, 189, 63, 590_kJ, 60 },
        { itype_heavy_rail_rifle, itype_afs_rail_penetrator, 110, 55, 100_kJ, 24 },
    };
    for( const railgun_design &design : designs ) {
        CAPTURE( design.gun.str(), design.ammo.str() );
        const item gun( design.gun );
        const damage_instance di = gun.gun_damage( design.ammo );
        REQUIRE( di.damage_units.size() == 1 );
        CHECK( di.damage_units.front().amount == Approx( design.damage ) );
        CHECK( di.damage_units.front().res_pen == Approx( design.pen ) );
        CHECK( gun.get_gun_energy_drain() == design.drain );
        CHECK( gun.gun_noise().volume == design.noise );
    }
    CHECK( item( itype_afs_rebar_rifle ).get_gun_energy_drain() == 65_kJ );

    // A muzzle shunt quietens the rail pistol to 70%
    item pistol( itype_afs_rail_pistol );
    REQUIRE( pistol.put_in( item( itype_afs_rail_muzzle_shunt ), pocket_type::MOD ).success() );
    CHECK( pistol.gun_noise().volume == 16 );
    CHECK( pistol.gun_rail_wear_multiplier() == Approx( 0.8 ) );
}

TEST_CASE( "the_rail_handcannon_fires_a_stub_from_a_ups", "[gun][rail_wear]" )
{
    if( !itype_afs_rail_handcannon.is_valid() ) {
        return; // Aftershock is not loaded
    }
    clear_map();
    clear_avatar();
    map &here = get_map();
    avatar &shooter = get_avatar();
    shooter.str_max = 10;
    shooter.reset_stats();

    shooter.worn.wear_item( shooter, item( itype_debug_backpack ), false, false );
    item ups( itype_UPS_off );
    item cell( itype_heavy_plus_battery_cell );
    cell.ammo_set( cell.ammo_default() );
    REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    shooter.i_add( ups );

    item handcannon( itype_afs_rail_handcannon );
    REQUIRE( shooter.wield( handcannon ) );
    item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    item_location stub = shooter.i_add( item( itype_afs_rail_stub_steel, calendar::turn, 1 ) );
    REQUIRE( stub );
    REQUIRE( gun->reload( shooter, stub, 1 ) );
    REQUIRE( gun->ammo_remaining() == 1 );

    const units::energy ups_before = shooter.available_ups();
    REQUIRE( ups_before >= 188_kJ );
    const int stamina_before = shooter.get_stamina();
    const tripoint_bub_ms target = shooter.pos_bub() + tripoint_rel_ms( 3, 0, 0 );
    REQUIRE( shooter.fire_gun( here, target, 1, *gun ) == 1 );
    CHECK( gun->ammo_remaining() == 0 );
    CHECK( shooter.available_ups() == ups_before - 188_kJ );
    CHECK( gun->gun_rail_wear() == Approx( 1.0 / gun->type->gun->rail_life ) );
    CHECK( shooter.get_stamina() < stamina_before );
}
