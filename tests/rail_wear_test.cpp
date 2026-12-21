#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activity_handlers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "character_attire.h"
#include "coordinates.h"
#include "damage.h"
#include "debug.h"
#include "fault.h"
#include "flag.h"
#include "item.h"
#include "item_factory.h"
#include "item_location.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "map.h"
#include "map_helpers.h"
#include "player_activity.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "point.h"
#include "ret_val.h"
#include "translation.h"
#include "type_id.h"
#include "units.h"
#include "vehicle.h"

static const activity_id ACT_MEND_ITEM( "ACT_MEND_ITEM" );

static const fault_fix_id fault_fix_mend_gun_rails_dress( "mend_gun_rails_dress" );
static const fault_fix_id fault_fix_mend_gun_rails_dress_alloy( "mend_gun_rails_dress_alloy" );
static const fault_fix_id fault_fix_mend_gun_rails_replace_alloy( "mend_gun_rails_replace_alloy" );
static const fault_fix_id
fault_fix_mend_gun_rails_replace_alloy_copper( "mend_gun_rails_replace_alloy_copper" );
static const fault_fix_id fault_fix_test_fix_worn_part( "test_fix_worn_part" );
static const fault_fix_id
fault_fix_test_fix_worn_part_preventive( "test_fix_worn_part_preventive" );

static const fault_id fault_gun_rails_burnt_out( "fault_gun_rails_burnt_out" );
static const fault_id fault_gun_rails_burnt_out_alloy( "fault_gun_rails_burnt_out_alloy" );
static const fault_id fault_gun_rails_burnt_out_compact( "fault_gun_rails_burnt_out_compact" );
static const fault_id fault_gun_rails_burnt_out_heavy( "fault_gun_rails_burnt_out_heavy" );
static const fault_id fault_gun_rails_pitted( "fault_gun_rails_pitted" );
static const fault_id fault_gun_rails_pitted_alloy( "fault_gun_rails_pitted_alloy" );
static const fault_id fault_gun_rails_pitted_compact( "fault_gun_rails_pitted_compact" );
static const fault_id fault_gun_rails_pitted_heavy( "fault_gun_rails_pitted_heavy" );
static const fault_id fault_overheat_safety( "fault_overheat_safety" );
static const fault_id fault_test_fault_worn_part( "test_fault_worn_part" );

static const itype_id itype_12mm( "12mm" );
static const itype_id itype_UPS_off( "UPS_off" );
static const itype_id itype_afs_material_1( "afs_material_1" );
static const itype_id itype_afs_rail_amr( "afs_rail_amr" );
static const itype_id itype_afs_rail_augment( "afs_rail_augment" );
static const itype_id itype_afs_rail_cannon( "afs_rail_cannon" );
static const itype_id itype_afs_rail_carbine( "afs_rail_carbine" );
static const itype_id itype_afs_rail_carbine_makeshift( "afs_rail_carbine_makeshift" );
static const itype_id itype_afs_rail_handcannon( "afs_rail_handcannon" );
static const itype_id itype_afs_rail_muzzle_shunt( "afs_rail_muzzle_shunt" );
static const itype_id itype_afs_rail_overdrive( "afs_rail_overdrive" );
static const itype_id itype_afs_rail_penetrator( "afs_rail_penetrator" );
static const itype_id itype_afs_rail_pistol( "afs_rail_pistol" );
static const itype_id itype_afs_rail_pulse_network( "afs_rail_pulse_network" );
static const itype_id itype_afs_rail_stub_rebar( "afs_rail_stub_rebar" );
static const itype_id itype_afs_rail_stub_steel( "afs_rail_stub_steel" );
static const itype_id itype_afs_rebar_rifle( "afs_rebar_rifle" );
static const itype_id itype_coilgun( "coilgun" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_exo_rod_launcher( "exo_rod_launcher" );
static const itype_id itype_goggles_welding( "goggles_welding" );
static const itype_id itype_hacksaw( "hacksaw" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_heavy_plus_battery_cell( "heavy_plus_battery_cell" );
static const itype_id itype_heavy_rail_rifle( "heavy_rail_rifle" );
static const itype_id itype_hk_g80( "hk_g80" );
static const itype_id itype_medium_battery_cell( "medium_battery_cell" );
static const itype_id itype_metal_file( "metal_file" );
static const itype_id itype_mining_rod( "mining_rod" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_oxy_torch( "oxy_torch" );
static const itype_id itype_plastic_chunk( "plastic_chunk" );
static const itype_id itype_qt_steel_chunk( "qt_steel_chunk" );
static const itype_id itype_rebar_rail( "rebar_rail" );
static const itype_id itype_scrap_copper( "scrap_copper" );
static const itype_id itype_screwdriver( "screwdriver" );
static const itype_id itype_solder_wire( "solder_wire" );
static const itype_id itype_soldering_iron_portable( "soldering_iron_portable" );
static const itype_id itype_steel_rail( "steel_rail" );
static const itype_id itype_test_maintained_widget( "test_maintained_widget" );
static const itype_id itype_test_rail_insert( "test_rail_insert" );
static const itype_id itype_test_railgun( "test_railgun" );
static const itype_id itype_welding_rod_steel( "welding_rod_steel" );
static const itype_id itype_weldtank( "weldtank" );
static const itype_id itype_wrench( "wrench" );

static const vpart_id vpart_turret_hk_g80( "turret_hk_g80" );

static const vproto_id vehicle_prototype_test_turret_rig( "test_turret_rig" );

// The test railgun wears its rails out in 10 shots
static constexpr int test_rail_life = 10;

static float total_damage( const item &gun )
{
    return gun.gun_damage( false ).total_damage();
}

static int shown_rail_life( const item &gun )
{
    std::vector<iteminfo> info;
    gun.info( info, &iteminfo_query::all, 1 );
    for( const iteminfo &line : info ) {
        if( line.sName == "Rail life: " ) {
            return static_cast<int>( line.dValue );
        }
    }
    return -1;
}

// Finishes mending a fault with a fix, as the mend activity does once its time is up
static void finish_mending( Character &you, const item_location &gun, const fault_id &fault,
                            const fault_fix_id &fix )
{
    player_activity act( ACT_MEND_ITEM );
    act.name = fault.str();
    act.str_values.emplace_back( fix.str() );
    act.targets.push_back( gun );
    activity_handlers::mend_item_finish( &act, &you );
}

static void give_ups( avatar &you )
{
    you.worn.wear_item( you, item( itype_debug_backpack ), false, false );
    item ups( itype_UPS_off );
    item cell( itype_heavy_plus_battery_cell );
    cell.ammo_set( cell.ammo_default() );
    REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    you.i_add( ups );
}

// Wields the test railgun loaded with five nails
static item_location wield_loaded_test_railgun( avatar &you )
{
    item railgun( itype_test_railgun );
    REQUIRE( you.wield( railgun ) );
    item_location gun = you.get_wielded_item();
    REQUIRE( gun );
    item_location nails = you.i_add( item( itype_nail, calendar::turn, 5 ) );
    REQUIRE( nails );
    REQUIRE( gun->reload( you, nails, 5 ) );
    return gun;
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
    // Burnt out is past pitted, so only replacing the rails is offered
    CHECK_FALSE( gun.has_fault( fault_gun_rails_pitted ) );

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
    while( !gun.has_fault( fault_gun_rails_pitted_alloy ) && shots < rail_life ) {
        shooter.handle_rail_wear( gun );
        ++shots;
    }
    CHECK( shots == Approx( rail_life / 2.0 ).margin( 1 ) );
    while( !gun.has_fault_flag( "RUINED_GUN" ) && shots < rail_life * 2 ) {
        shooter.handle_rail_wear( gun );
        ++shots;
    }
    CHECK( shots == Approx( rail_life ).margin( 1 ) );
    CHECK( gun.has_fault( fault_gun_rails_burnt_out_alloy ) );
}

TEST_CASE( "firing_a_railgun_wears_its_rails_and_heavy_recoil_tires_the_arms", "[gun][rail_wear]" )
{
    clear_map();
    clear_avatar();
    map &here = get_map();
    avatar &shooter = get_avatar();
    shooter.str_max = 10;
    shooter.reset_stats();
    give_ups( shooter );
    item_location gun = wield_loaded_test_railgun( shooter );
    REQUIRE( gun->get_min_str() > 0 );

    const int stamina_before = shooter.get_stamina();
    const tripoint_bub_ms target = shooter.pos_bub() + tripoint_rel_ms( 5, 0, 0 );
    REQUIRE( shooter.fire_gun( here, target, 1, *gun ) == 1 );
    CHECK( gun->gun_rail_wear() == Approx( 1.0 / test_rail_life ) );
    CHECK( shooter.get_stamina() < stamina_before );

    // A vehicle mount takes the kick, so firing a mounted gun doesn't tire whoever aims it
    gun->set_flag( flag_VEHICLE );
    const int stamina_mounted = shooter.get_stamina();
    REQUIRE( shooter.fire_gun( here, target, 1, *gun ) == 1 );
    CHECK( gun->gun_rail_wear() == Approx( 2.0 / test_rail_life ) );
    CHECK( shooter.get_stamina() == stamina_mounted );
}

TEST_CASE( "railguns_are_offered_only_their_own_rail_repairs", "[gun][rail_wear]" )
{
    int alloy_railguns = 0;
    int bare_copper_railguns = 0;
    for( const itype *type : item_controller->all() ) {
        if( !type->gun || type->gun->rail_life <= 0 ) {
            continue;
        }
        const item gun( type );
        const std::set<fault_id> potential = gun.faults_potential();
        bool saw_alloy = false;
        bool saw_bare = false;
        for( const fault_id &fault : potential ) {
            if( fault->type() != "gun_rail_wear" && fault->type() != "gun_overheat_melting" ) {
                continue;
            }
            const bool is_alloy = fault.str().find( "_alloy" ) != std::string::npos;
            saw_alloy |= is_alloy;
            saw_bare |= !is_alloy;
            CAPTURE( type->get_id().str(), fault.str() );
            // Bare-copper railguns offer dressing + replacement when pitted (1 replacement when
            // burnt out); alloy-rail railguns offer dressing + alloy/copper replacement when
            // pitted (alloy + copper replacement when burnt out), never repairs for another size
            const size_t expected_fixes = ( fault->type() == "gun_rail_wear" ? 1 : 0 ) +
                                          ( is_alloy ? 2 : 1 );
            CHECK( fault->get_fixes().size() == expected_fixes );
            std::set<std::string> names;
            for( const fault_fix_id &fix : fault->get_fixes() ) {
                CAPTURE( fix.str() );
                CHECK( names.insert( fix->name.translated() ).second );
                for( const fault_id &removed : fix->faults_removed ) {
                    CHECK( potential.count( removed ) == 1 );
                }
                // Rails can be replaced before they pit, but there is nothing to dress until then
                CHECK( fix->preventive == ( fix->name.translated() != "Dress rails" ) );
            }
        }
        CHECK( saw_alloy != saw_bare );
        if( saw_alloy ) {
            ++alloy_railguns;
        } else if( saw_bare ) {
            ++bare_copper_railguns;
        }
    }
    CHECK( alloy_railguns > 0 );
    CHECK( bare_copper_railguns > 0 );
}

TEST_CASE( "the_g80_lacks_the_faults_of_cartridge_guns", "[gun][rail_wear]" )
{
    for( const fault_id &fault : item( itype_hk_g80 ).faults_potential() ) {
        CAPTURE( fault.str() );
        CHECK( ( fault->type() == "gun_rail_wear" || fault->type() == "gun_overheat_melting" ) );
    }
}

TEST_CASE( "dressing_rails_buys_fewer_shots_each_time", "[gun][rail_wear]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.worn.wear_item( you, item( itype_debug_backpack ), false, false );
    you.i_add( item( itype_metal_file ) );
    you.i_add( item( itype_screwdriver ) );
    item_location gun = you.i_add( item( itype_hk_g80 ) );
    REQUIRE( gun );
    const int rail_life = gun->type->gun->rail_life;

    // Fire until the rails pit, dress them, and do it again three times
    std::vector<int> shots_to_pit;
    int shots = 0;
    int since_dressing = 0;
    while( shots_to_pit.size() < 4 ) {
        REQUIRE( shots < rail_life * 2 );
        you.handle_rail_wear( *gun );
        ++shots;
        ++since_dressing;
        if( gun->has_fault( fault_gun_rails_pitted_alloy ) ) {
            shots_to_pit.push_back( since_dressing );
            since_dressing = 0;
            if( shots_to_pit.size() < 4 ) {
                const double wear = gun->gun_rail_wear();
                finish_mending( you, gun, fault_gun_rails_pitted_alloy,
                                fault_fix_mend_gun_rails_dress_alloy );
                REQUIRE_FALSE( gun->has_fault( fault_gun_rails_pitted_alloy ) );
                // Wear worth a fifth of the rails off, from rails filed to 85% of what they were
                CHECK( gun->gun_rail_wear() == Approx( ( wear - 0.2 ) / 0.85 ).margin( 0.001 ) );
            }
        }
    }
    CAPTURE( shots_to_pit );
    CHECK( shots_to_pit[0] == Approx( rail_life / 2.0 ).margin( 1 ) );
    CHECK( shots_to_pit[1] > shots_to_pit[2] );
    CHECK( shots_to_pit[2] > shots_to_pit[3] );

    // Then run the dressed rails to burnout
    while( !gun->has_fault_flag( "RUINED_GUN" ) ) {
        REQUIRE( shots < rail_life * 2 );
        you.handle_rail_wear( *gun );
        ++shots;
    }
    CHECK( gun->has_fault( fault_gun_rails_burnt_out_alloy ) );
    CHECK_FALSE( gun->has_fault( fault_gun_rails_pitted_alloy ) );
    CHECK( gun->gun_rail_wear() == Approx( 1.0 ) );
    // Three dressings add an eighth to the rails' life, and no number of them adds a third
    CHECK( shots == Approx( rail_life * 1.129 ).epsilon( 0.01 ) );
    CHECK( shots < rail_life * 4 / 3 );
}

TEST_CASE( "dressing_rails_late_buys_no_more_than_dressing_them_at_once", "[gun][rail_wear]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.worn.wear_item( you, item( itype_debug_backpack ), false, false );
    you.i_add( item( itype_metal_file ) );
    you.i_add( item( itype_screwdriver ) );
    const auto shots_left_after_dressing = [&you]( double wear ) {
        item_location gun = you.i_add( item( itype_hk_g80 ) );
        REQUIRE( gun );
        gun->set_var( "rail_stock", 10000 );
        gun->set_var( "rail_wear", 10000 * wear );
        REQUIRE( gun->set_fault( fault_gun_rails_pitted_alloy, false, false ) );
        finish_mending( you, gun, fault_gun_rails_pitted_alloy, fault_fix_mend_gun_rails_dress_alloy );
        const double left = gun->get_var( "rail_stock", 0.0 ) - gun->get_var( "rail_wear", 0.0 );
        gun.remove_item();
        return left;
    };
    // Each dressing adds 5% of the rails' stock to their life, whenever it is done: before, a
    // dressing near burnout added nearly a quarter, and repeated late dressings could stretch the
    // rails to more than two and a half times their life
    CHECK( shots_left_after_dressing( 0.5 ) == Approx( 10000 * ( 0.5 + 0.05 ) ).margin( 1 ) );
    CHECK( shots_left_after_dressing( 0.95 ) == Approx( 10000 * ( 0.05 + 0.05 ) ).margin( 1 ) );
}

TEST_CASE( "alloy_railguns_support_field_expedient_copper_and_alloy_refits", "[gun][rail_wear]" )
{
    const auto give_items = []( avatar & you, const itype_id & id, int count ) {
        if( item( id ).count_by_charges() ) {
            you.i_add( item( id, calendar::turn, count ) );
        } else {
            for( int i = 0; i < count; ++i ) {
                you.i_add( item( id ) );
            }
        }
        you.invalidate_crafting_inventory();
    };

    clear_avatar();
    avatar &you = get_avatar();
    you.worn.wear_item( you, item( itype_debug_backpack ), false, false );
    you.i_add( item( itype_hacksaw ) );
    you.i_add( item( itype_metal_file ) );
    you.i_add( item( itype_hammer ) );
    you.i_add( item( itype_screwdriver ) );
    you.i_add( item( itype_wrench ) );
    item iron( itype_soldering_iron_portable );
    item cell( itype_medium_battery_cell );
    cell.ammo_set( cell.ammo_default() );
    REQUIRE( iron.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    you.i_add( iron );

    item_location gun = you.i_add( item( itype_hk_g80 ) );
    REQUIRE( gun );
    const int rail_life = gun->type->gun->rail_life;
    REQUIRE( shown_rail_life( *gun ) == rail_life );

    // Burn out the factory alloy rails
    for( int i = 0; i < rail_life; ++i ) {
        you.handle_rail_wear( *gun );
    }
    REQUIRE( gun->has_fault( fault_gun_rails_burnt_out_alloy ) );
    REQUIRE( gun->has_fault_flag( "RUINED_GUN" ) );

    // Field-expedient copper replacement gets the gun running at 25% of alloy rail life
    give_items( you, itype_solder_wire, 10 );
    give_items( you, itype_scrap_copper, 4 );
    give_items( you, itype_plastic_chunk, 2 );
    finish_mending( you, gun, fault_gun_rails_burnt_out_alloy,
                    fault_fix_mend_gun_rails_replace_alloy_copper );
    CHECK_FALSE( gun->has_fault( fault_gun_rails_burnt_out_alloy ) );
    CHECK_FALSE( gun->has_fault_flag( "RUINED_GUN" ) );
    CHECK( gun->gun_rail_wear() == Approx( 0.0 ) );
    CHECK( gun->get_var( "rail_stock", 0 ) == 2500 );
    CHECK( shown_rail_life( *gun ) == rail_life / 4 );

    // Copper-fitted rails pit at an eighth of alloy life and burn out at a quarter
    int shots = 0;
    while( !gun->has_fault( fault_gun_rails_pitted_alloy ) && shots < rail_life ) {
        you.handle_rail_wear( *gun );
        ++shots;
    }
    CHECK( shots == Approx( rail_life / 8.0 ).margin( 1 ) );
    while( !gun->has_fault_flag( "RUINED_GUN" ) && shots < rail_life ) {
        you.handle_rail_wear( *gun );
        ++shots;
    }
    CHECK( shots == Approx( rail_life / 4.0 ).margin( 1 ) );
    CHECK( gun->has_fault( fault_gun_rails_burnt_out_alloy ) );

    // Refit copper again so the gun has no fault, then upgrade preventively to full alloy rails
    give_items( you, itype_solder_wire, 10 );
    give_items( you, itype_scrap_copper, 4 );
    give_items( you, itype_plastic_chunk, 2 );
    finish_mending( you, gun, fault_gun_rails_burnt_out_alloy,
                    fault_fix_mend_gun_rails_replace_alloy_copper );
    REQUIRE( gun->faults.empty() );
    REQUIRE( gun->get_var( "rail_stock", 0 ) == 2500 );

    item torch( itype_oxy_torch );
    item tank( itype_weldtank );
    tank.ammo_set( tank.ammo_default() );
    REQUIRE( torch.put_in( tank, pocket_type::MAGAZINE_WELL ).success() );
    you.i_add( torch );
    you.i_add( item( itype_goggles_welding ) );
    give_items( you, itype_welding_rod_steel, 10 );
    give_items( you, itype_solder_wire, 10 );
    give_items( you, itype_scrap_copper, 4 );
    give_items( you, itype_plastic_chunk, 2 );
    give_items( you, itype_qt_steel_chunk, 2 );
    finish_mending( you, gun, fault_gun_rails_burnt_out_alloy,
                    fault_fix_mend_gun_rails_replace_alloy );
    CHECK( gun->faults.empty() );
    CHECK( gun->gun_rail_wear() == Approx( 0.0 ) );
    CHECK( gun->get_var( "rail_stock", 0 ) == 10000 );
    CHECK( shown_rail_life( *gun ) == rail_life );

    // With Aftershock loaded, composite alloy also satisfies rail_alloy_reinforcement
    if( itype_afs_material_1.is_valid() ) {
        gun->set_var( "rail_stock", 2500 );
        give_items( you, itype_welding_rod_steel, 10 );
        give_items( you, itype_solder_wire, 10 );
        give_items( you, itype_scrap_copper, 4 );
        give_items( you, itype_plastic_chunk, 2 );
        give_items( you, itype_afs_material_1, 2 );
        finish_mending( you, gun, fault_gun_rails_burnt_out_alloy,
                        fault_fix_mend_gun_rails_replace_alloy );
        CHECK( gun->get_var( "rail_stock", 0 ) == 10000 );
        CHECK( shown_rail_life( *gun ) == rail_life );
    }
}

TEST_CASE( "dressing_rails_with_no_recorded_stock_leaves_it_unset", "[gun][rail_wear]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.worn.wear_item( you, item( itype_debug_backpack ), false, false );
    you.i_add( item( itype_metal_file ) );
    you.i_add( item( itype_screwdriver ) );
    item_location gun = you.i_add( item( itype_test_railgun ) );
    REQUIRE( gun );
    gun->set_var( "rail_wear", 5000 );
    REQUIRE( gun->set_fault( fault_gun_rails_pitted, true, false ) );
    REQUIRE_FALSE( gun->has_var( "rail_stock" ) );

    finish_mending( you, gun, fault_gun_rails_pitted, fault_fix_mend_gun_rails_dress );
    CHECK_FALSE( gun->has_fault( fault_gun_rails_pitted ) );
    CHECK_FALSE( gun->has_var( "rail_stock" ) );
    CHECK( gun->gun_rail_wear() == Approx( 0.3 ) );
}

TEST_CASE( "preventive_fixes_can_be_done_before_the_fault_appears", "[fault][rail_wear]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    item_location widget = you.i_add( item( itype_test_maintained_widget ) );
    REQUIRE( widget );
    REQUIRE( widget->faults.empty() );
    widget->set_var( "wear", 5 );

    SECTION( "only the preventive fix is offered on a sound item" ) {
        you.mend_item( item_location( widget ), false );
        REQUIRE( you.activity.id() == ACT_MEND_ITEM );
        REQUIRE( you.activity.str_values.size() == 1 );
        CHECK( you.activity.str_values[0] == fault_fix_test_fix_worn_part_preventive.str() );
        activity_handlers::mend_item_finish( &you.activity, &you );
        CHECK( widget->get_var( "wear", -1 ) == 0 );
        CHECK( widget->faults.empty() );
    }

    SECTION( "a fix that isn't preventive needs the fault" ) {
        const std::string error = capture_debugmsg_during( [&]() {
            finish_mending( you, widget, fault_test_fault_worn_part, fault_fix_test_fix_worn_part );
        } );
        CHECK_THAT( error, Catch::Contains( "does not have fault" ) );
        CHECK( widget->get_var( "wear", -1 ) == 5 );
        REQUIRE( widget->set_fault( fault_test_fault_worn_part, false, false ) );
        finish_mending( you, widget, fault_test_fault_worn_part, fault_fix_test_fix_worn_part );
        CHECK( widget->get_var( "wear", -1 ) == 1 );
        CHECK( widget->faults.empty() );
    }
}

TEST_CASE( "the_rail_life_shown_shrinks_as_the_rails_are_dressed", "[gun][rail_wear]" )
{
    item gun( itype_hk_g80 );
    const int rail_life = gun.type->gun->rail_life;
    CHECK( shown_rail_life( gun ) == rail_life );
    gun.set_var( "rail_stock", 8500 );
    CHECK( shown_rail_life( gun ) == Approx( rail_life * 0.85 ).margin( 1 ) );
}

TEST_CASE( "ruined_or_overheated_railguns_do_not_fire", "[gun][rail_wear]" )
{
    clear_map();
    clear_avatar();
    map &here = get_map();
    avatar &shooter = get_avatar();
    shooter.str_max = 10;
    shooter.reset_stats();
    give_ups( shooter );

    SECTION( "from the hand" ) {
        item_location gun = wield_loaded_test_railgun( shooter );
        REQUIRE( gun->set_fault( fault_gun_rails_burnt_out, true, false ) );
        const tripoint_bub_ms target = shooter.pos_bub() + tripoint_rel_ms( 5, 0, 0 );
        CHECK( shooter.fire_gun( here, target, 1, *gun ) == 0 );
        CHECK( gun->ammo_remaining() == 5 );
        CHECK( gun->gun_rail_wear() == 0.0 );
    }

    SECTION( "from a vehicle turret" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, tripoint_bub_ms( 65, 65, 0 ),
                                         270_degrees, 0, 2, false, true );
        REQUIRE( veh );
        const int turret_index = veh->install_part( here, point_rel_ms::zero, vpart_turret_hk_g80 );
        REQUIRE( turret_index >= 0 );
        vehicle_part &vp = veh->part( turret_index );
        const auto &[charge, capacity] = veh->battery_power_level();
        veh->charge_battery( here, capacity, false );
        REQUIRE( vp.ammo_set( vp.get_base().ammo_default() ) > 0 );
        turret_data turret = veh->turret_query( vp );
        REQUIRE( turret );
        REQUIRE( turret.query() == turret_data::status::ready );

        REQUIRE( turret.base()->set_fault( fault_gun_rails_burnt_out_alloy, true, false ) );
        CHECK( turret.query() == turret_data::status::inoperable );
        turret.base()->remove_fault( fault_gun_rails_burnt_out_alloy );
        CHECK( turret.query() == turret_data::status::ready );
        REQUIRE( turret.base()->set_fault( fault_overheat_safety, true, false ) );
        CHECK( turret.query() == turret_data::status::inoperable );

        here.destroy_vehicle( veh );
    }
}

TEST_CASE( "overheating_burns_rails_out_completely", "[gun][rail_wear]" )
{
    if( !itype_afs_rail_cannon.is_valid() ) {
        return; // Aftershock is not loaded
    }
    clear_avatar();
    Character &shooter = get_player_character();
    item gun( itype_afs_rail_cannon );
    gun.set_var( "rail_wear", 6000 );
    REQUIRE( gun.set_fault( fault_gun_rails_pitted_heavy, false, false ) );
    // The cannon has no overheat safety, so an overheat melts its rails four times in eleven
    for( int i = 0; i < 100 && !gun.has_fault_flag( "RUINED_GUN" ); ++i ) {
        gun.set_var( "gun_heat", 1000 );
        shooter.handle_gun_overheat( gun );
    }
    REQUIRE( gun.has_fault( fault_gun_rails_burnt_out_heavy ) );
    CHECK_FALSE( gun.has_fault( fault_gun_rails_pitted_heavy ) );
    CHECK( gun.gun_rail_wear() == Approx( 1.0 ) );
}

// The damage, armour penetration, energy, noise and rail life Aftershock's railguns were designed with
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
        int rail_life;
    };
    const std::vector<railgun_design> designs = {
        { itype_hk_g80, itype_12mm, 50, 40, 16_kJ, 24, 5000 },
        { itype_afs_rail_pistol, itype_12mm, 29, 23, 6_kJ, 24, 4000 },
        { itype_afs_rail_carbine, itype_12mm, 45, 37, 13_kJ, 24, 4500 },
        { itype_afs_rail_carbine_makeshift, itype_12mm, 37, 30, 26_kJ, 50, 600 },
        { itype_afs_rail_handcannon, itype_afs_rail_stub_rebar, 67, 33, 75_kJ, 80, 20 },
        { itype_afs_rail_handcannon, itype_afs_rail_stub_steel, 67, 48, 75_kJ, 80, 20 },
        { itype_afs_rail_amr, itype_afs_rail_penetrator, 189, 70, 160_kJ, 54, 1400 },
        { itype_afs_rail_cannon, itype_afs_rail_penetrator, 189, 63, 320_kJ, 60, 160 },
        { itype_heavy_rail_rifle, itype_afs_rail_penetrator, 110, 55, 100_kJ, 24, 600 },
        // Rail stakes add to the gun's damage and penetration, as the penetrator does
        { itype_afs_rail_amr, itype_rebar_rail, 189, 40, 160_kJ, 54, 1400 },
        { itype_afs_rail_cannon, itype_rebar_rail, 189, 33, 320_kJ, 60, 160 },
        { itype_heavy_rail_rifle, itype_rebar_rail, 110, 25, 100_kJ, 24, 600 },
        { itype_heavy_rail_rifle, itype_steel_rail, 105, 40, 100_kJ, 24, 600 },
        { itype_afs_rebar_rifle, itype_rebar_rail, 70, 25, 55_kJ, 24, 450 },
        { itype_exo_rod_launcher, itype_mining_rod, 80, 40, 50_kJ, 24, 2500 },
    };
    for( const railgun_design &design : designs ) {
        CAPTURE( design.gun.str(), design.ammo.str() );
        const item gun( design.gun );
        const damage_instance di = gun.gun_damage( design.ammo );
        REQUIRE( di.damage_units.size() == 1 );
        CHECK( di.total_damage() == Approx( design.damage ) );
        CHECK( di.damage_units.front().res_pen == Approx( design.pen ) );
        CHECK( gun.get_gun_energy_drain() == design.drain );
        CHECK( gun.gun_noise().volume == design.noise );
        CHECK( gun.type->gun->rail_life == design.rail_life );
    }

    // Railgun mods scale a stake's damage proportionally rather than adding a separate hit
    const std::vector<std::pair<itype_id, float>> mod_damages = {
        { itype_afs_rail_pulse_network, 70.0f * 0.95f },
        { itype_afs_rail_overdrive, 70.0f * 1.15f },
        { itype_afs_rail_augment, 70.0f * 1.08f },
    };
    for( const std::pair<itype_id, float> &mod_damage : mod_damages ) {
        CAPTURE( mod_damage.first.str() );
        item rebar_rifle( itype_afs_rebar_rifle );
        REQUIRE( rebar_rifle.put_in( item( mod_damage.first ), pocket_type::MOD ).success() );
        const damage_instance di = rebar_rifle.gun_damage( itype_rebar_rail );
        REQUIRE( di.damage_units.size() == 1 );
        CHECK( di.total_damage() == Approx( mod_damage.second ) );
    }

    // Overdrive scales heavy railgun damage proportionally too, and reports its multiplier
    item amr( itype_afs_rail_amr );
    item overdrive( itype_afs_rail_overdrive );
    std::vector<iteminfo> mod_info;
    overdrive.info( mod_info, &iteminfo_query::all, 1 );
    bool found_dmg_mult = false;
    for( const iteminfo &line : mod_info ) {
        if( line.sName == "Damage multiplier: " ) {
            CHECK( line.dValue == Approx( 1.15 ) );
            found_dmg_mult = true;
        }
    }
    CHECK( found_dmg_mult );
    REQUIRE( amr.put_in( overdrive, pocket_type::MOD ).success() );
    CHECK( amr.gun_damage( itype_afs_rail_penetrator ).total_damage() == Approx( 189.0f * 1.15f ) );
    CHECK( amr.get_gun_energy_drain() == 240_kJ );

    // Augmenting rails reduce power draw and wear as well as boosting punch
    item aug_amr( itype_afs_rail_amr );
    REQUIRE( aug_amr.put_in( item( itype_afs_rail_augment ), pocket_type::MOD ).success() );
    CHECK( aug_amr.gun_damage( itype_afs_rail_penetrator ).total_damage() == Approx( 189.0f * 1.08f ) );
    CHECK( aug_amr.get_gun_energy_drain() == 136_kJ );
    CHECK( aug_amr.gun_rail_wear_multiplier() == Approx( 0.75 ) );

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
    give_ups( shooter );

    item handcannon( itype_afs_rail_handcannon );
    REQUIRE( shooter.wield( handcannon ) );
    item_location gun = shooter.get_wielded_item();
    REQUIRE( gun );
    item_location stub = shooter.i_add( item( itype_afs_rail_stub_steel, calendar::turn, 1 ) );
    REQUIRE( stub );
    REQUIRE( gun->reload( shooter, stub, 1 ) );
    REQUIRE( gun->ammo_remaining() == 1 );

    const units::energy ups_before = shooter.available_ups();
    REQUIRE( ups_before >= 75_kJ );
    const int stamina_before = shooter.get_stamina();
    const tripoint_bub_ms target = shooter.pos_bub() + tripoint_rel_ms( 3, 0, 0 );
    REQUIRE( shooter.fire_gun( here, target, 1, *gun ) == 1 );
    CHECK( gun->ammo_remaining() == 0 );
    CHECK( shooter.available_ups() == ups_before - 75_kJ );
    CHECK( gun->gun_rail_wear() == Approx( 1.0 / 20.0 ) );
    CHECK( shooter.get_stamina() < stamina_before );

    // The handcannon's short bare copper rails pit at 10 shots and burn out at 20
    for( int i = 1; i < 10; ++i ) {
        shooter.handle_rail_wear( *gun );
    }
    CHECK( gun->has_fault( fault_gun_rails_pitted_compact ) );
    CHECK_FALSE( gun->has_fault_flag( "RUINED_GUN" ) );
    for( int i = 10; i < 20; ++i ) {
        shooter.handle_rail_wear( *gun );
    }
    CHECK( gun->has_fault( fault_gun_rails_burnt_out_compact ) );
    CHECK( gun->has_fault_flag( "RUINED_GUN" ) );
}
