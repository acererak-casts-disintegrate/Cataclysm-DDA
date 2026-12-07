#include <array>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "construction.h"
#include "coordinates.h"
#include "debug.h"
#include "item.h"
#include "item_group.h"
#include "map.h"
#include "map_helpers.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "omdata.h"
#include "options_helpers.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "player_helpers.h"
#include "point.h"
#include "ret_val.h"
#include "type_id.h"
#include "units.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"

static const construction_str_id
construction_constr_repair_wind_turbine_generator( "constr_repair_wind_turbine_generator" );

static const furn_str_id furn_f_electrical_conduit( "f_electrical_conduit" );
static const furn_str_id furn_f_null( "f_null" );
static const furn_str_id furn_f_wind_turbine_generator_broken( "f_wind_turbine_generator_broken" );
static const furn_str_id furn_f_wind_turbine_rotor( "f_wind_turbine_rotor" );
static const furn_str_id furn_f_wind_turbine_switchgear( "f_wind_turbine_switchgear" );

static const itype_id itype_battery( "battery" );
static const itype_id itype_extension_cable( "extension_cable" );
static const itype_id itype_test_storage_battery( "test_storage_battery" );
static const itype_id itype_wind_turbine_switchgear( "wind_turbine_switchgear" );
static const itype_id itype_xl_wind_turbine( "xl_wind_turbine" );

static const skill_id skill_electronics( "electronics" );
static const skill_id skill_mechanics( "mechanics" );

static const ter_str_id ter_t_ladder_up_down( "t_ladder_up_down" );
static const ter_str_id ter_t_metal_floor_no_roof( "t_metal_floor_no_roof" );
static const ter_str_id ter_t_wall_metal( "t_wall_metal" );

static const vpart_id vpart_ap_test_storage_battery( "ap_test_storage_battery" );
static const vpart_id vpart_ap_wind_turbine_generator( "ap_wind_turbine_generator" );
static const vpart_id vpart_ap_wind_turbine_switchgear( "ap_wind_turbine_switchgear" );

static item empty_test_battery()
{
    item bat( itype_test_storage_battery );
    bat.ammo_set( itype_battery, 0 );
    return bat;
}

// Builds a minimal vertical wind turbine tower layout across Z=0..8 in a single OMT.
static void build_tower_column( map &here, const point_bub_ms &conduit_xy, bool with_switchgear,
                                bool with_rotor )
{
    set_time_to_day();
    for( int z = 0; z <= 8; ++z ) {
        const tripoint_bub_ms conduit_pos( conduit_xy, z );
        here.ter_set( conduit_pos, ter_t_metal_floor_no_roof );
        here.ter_set( conduit_pos + tripoint_rel_ms( 1, 0, 0 ), ter_t_metal_floor_no_roof );
        here.ter_set( conduit_pos + tripoint_rel_ms( 2, 0, 0 ), ter_t_metal_floor_no_roof );
        if( z >= 1 ) {
            here.furn_set( conduit_pos, furn_f_electrical_conduit );
        }
    }

    // Surround the nacelle generator at Z=8 with metal walls (BLOCK_WIND) to mirror real mapgen.
    const tripoint_bub_ms gen_pos( conduit_xy + point_rel_ms( 1, 0 ), 8 );
    for( int dx = -2; dx <= 2; ++dx ) {
        here.ter_set( gen_pos + tripoint_rel_ms( dx, -2, 0 ), ter_t_wall_metal );
        here.ter_set( gen_pos + tripoint_rel_ms( dx, 2, 0 ), ter_t_wall_metal );
    }
    for( int dy = -1; dy <= 1; ++dy ) {
        here.ter_set( gen_pos + tripoint_rel_ms( -2, dy, 0 ), ter_t_wall_metal );
        here.ter_set( gen_pos + tripoint_rel_ms( 2, dy, 0 ), ter_t_wall_metal );
    }

    if( with_rotor ) {
        const tripoint_bub_ms rotor_pos = gen_pos + tripoint_rel_ms( 0, -4, 0 );
        here.ter_set( rotor_pos, ter_t_metal_floor_no_roof );
        here.furn_set( rotor_pos, furn_f_wind_turbine_rotor );
    }

    Character &you = get_player_character();
    REQUIRE( place_appliance( here, gen_pos, vpart_ap_wind_turbine_generator, you ) );

    if( with_switchgear ) {
        const tripoint_bub_ms sw_pos( conduit_xy, 0 );
        REQUIRE( place_appliance( here, sw_pos, vpart_ap_wind_turbine_switchgear, you ) );
    }
}

TEST_CASE( "utility_wind_turbine_power_and_rotor_dependency", "[wind_turbine][vehicle]" )
{
    clear_map( 0, 9 );
    clear_avatar();
    map &here = get_map();

    // Place the nacelle well inside an OMT so rotor_pos and gen_pos share the same OMT.
    const point_bub_ms conduit_xy( 35, 35 );
    build_tower_column( here, conduit_xy, false, true );

    const tripoint_bub_ms gen_pos( conduit_xy + point_rel_ms( 1, 0 ), 8 );
    const tripoint_bub_ms rotor_pos = gen_pos + tripoint_rel_ms( 0, -4, 0 );
    const optional_vpart_position vp = here.veh_at( gen_pos );
    REQUIRE( vp );
    vehicle &gen_veh = vp->vehicle();

    scoped_weather_override weather_clear( WEATHER_CLEAR );
    weather_clear.with_windspeed( 10 );

    // At Z=8 with 10 mph surface wind, open wind is 10 + 8 * min(5, 10) = 50 mph.
    // 270 W/mph * 50 mph = 13500 W, unaffected by surrounding nacelle walls.
    CHECK( gen_veh.total_wind_epower( here ) == 13500_W );

    // Dead calm produces 0 W even at Z=8.
    weather_clear.with_windspeed( 0 );
    CHECK( gen_veh.total_wind_epower( here ) == 0_W );

    // Restoring wind restores full output.
    weather_clear.with_windspeed( 10 );
    CHECK( gen_veh.total_wind_epower( here ) == 13500_W );

    // Removing the external rotor assembly drops generator output to 0 W.
    here.furn_set( rotor_pos, furn_f_null );
    CHECK( gen_veh.total_wind_epower( here ) == 0_W );
}

TEST_CASE( "utility_wind_turbine_vertical_conduit_and_switchgear", "[wind_turbine][vehicle]" )
{
    clear_map( 0, 9 );
    clear_avatar();
    map &here = get_map();

    const point_bub_ms conduit_xy( 35, 35 );
    build_tower_column( here, conduit_xy, true, true );

    const tripoint_bub_ms gen_pos( conduit_xy + point_rel_ms( 1, 0 ), 8 );
    const tripoint_bub_ms bat_pos( conduit_xy + point_rel_ms( 1, 0 ), 0 );
    REQUIRE( place_appliance( here, bat_pos, vpart_ap_test_storage_battery,
                              get_player_character(), empty_test_battery() ) );

    const optional_vpart_position gen_vp = here.veh_at( gen_pos );
    const optional_vpart_position grid_vp = here.veh_at( bat_pos );
    REQUIRE( gen_vp );
    REQUIRE( grid_vp );
    vehicle &gen_veh = gen_vp->vehicle();
    vehicle &ground_grid = grid_vp->vehicle();

    // Z=0 switchgear+battery grid and Z=8 generator are linked with 0% loss via the conduit column.
    const std::map<vehicle *, float> from_top = gen_veh.search_connected_vehicles( here );
    REQUIRE( from_top.count( &ground_grid ) == 1 );
    CHECK( from_top.at( &ground_grid ) == Approx( 0.0f ) );

    const std::map<vehicle *, float> from_bottom = ground_grid.search_connected_vehicles( here );
    REQUIRE( from_bottom.count( &gen_veh ) == 1 );
    CHECK( from_bottom.at( &gen_veh ) == Approx( 0.0f ) );

    std::unordered_set<vehicle *> connected_set;
    ground_grid.get_connected_vehicles( here, connected_set );
    CHECK( connected_set.count( &gen_veh ) == 1 );

    // Charging for 5 minutes at 13.5 kW yields 13.5 * 300 = 4050 kJ in the Z=0 battery.
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    weather_clear.with_windspeed( 10 );
    gen_veh.last_update = calendar::turn;
    calendar::turn += 5_minutes;
    gen_veh.update_time( here, calendar::turn );
    CHECK( ground_grid.battery_left( here ) == 4050 );

    // Breaking a single conduit segment mid-tower severs the vertical link.
    const tripoint_bub_ms mid_conduit( conduit_xy, 4 );
    here.furn_set( mid_conduit, furn_f_null );
    CHECK( gen_veh.search_connected_vehicles( here ).count( &ground_grid ) == 0 );
    CHECK( ground_grid.search_connected_vehicles( here ).count( &gen_veh ) == 0 );

    calendar::turn += 5_minutes;
    gen_veh.update_time( here, calendar::turn );
    CHECK( ground_grid.battery_left( here ) == 4050 );

    // Restoring the conduit segment reconnects them automatically.
    here.furn_set( mid_conduit, furn_f_electrical_conduit );
    CHECK( gen_veh.search_connected_vehicles( here ).count( &ground_grid ) == 1 );
}

TEST_CASE( "utility_wind_turbine_dismantled_switchgear_cable_fallback", "[wind_turbine][vehicle]" )
{
    clear_map( 0, 9 );
    clear_avatar();
    map &here = get_map();

    // No ground switchgear at Z=0: player falls back to running an extension cord down the shaft.
    const point_bub_ms conduit_xy( 35, 35 );
    build_tower_column( here, conduit_xy, false, true );

    const tripoint_bub_ms gen_pos( conduit_xy + point_rel_ms( 1, 0 ), 8 );
    const tripoint_bub_ms bat1_pos( conduit_xy + point_rel_ms( 2, 0 ), 0 );
    const tripoint_bub_ms bat2_pos( conduit_xy + point_rel_ms( 3, 0 ), 0 );
    here.ter_set( bat2_pos, ter_t_metal_floor_no_roof );

    Character &you = get_player_character();
    REQUIRE( place_appliance( here, bat1_pos, vpart_ap_test_storage_battery,
                              you, empty_test_battery() ) );

    // A standard 10-tile extension cord reaches straight down 8 stories beside the ladder.
    item cord( itype_extension_cable );
    REQUIRE( cord.link_to( here.veh_at( gen_pos ), here.veh_at( bat1_pos ),
                           link_state::vehicle_port ).success() );

    // Merging a second battery into the Z=0 grid must keep the remote Z=8 cable link intact.
    REQUIRE( place_appliance( here, bat2_pos, vpart_ap_test_storage_battery,
                              you, empty_test_battery() ) );

    const optional_vpart_position gen_vp = here.veh_at( gen_pos );
    const optional_vpart_position grid_vp = here.veh_at( bat1_pos );
    REQUIRE( gen_vp );
    REQUIRE( grid_vp );
    vehicle &gen_veh = gen_vp->vehicle();
    vehicle &ground_grid = grid_vp->vehicle();

    const std::map<vehicle *, float> connected = gen_veh.search_connected_vehicles( here );
    REQUIRE( connected.count( &ground_grid ) == 1 );
    CHECK( connected.at( &ground_grid ) == Approx( 0.01f ) );

    // 5 minutes at 13.5 kW with 1% extension cord loss = 4050 - 41 (or 40) kJ.
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    weather_clear.with_windspeed( 10 );
    gen_veh.last_update = calendar::turn;
    calendar::turn += 5_minutes;
    gen_veh.update_time( here, calendar::turn );
    const int64_t charged = ground_grid.battery_left( here );
    CHECK( charged >= 4000 );
    CHECK( charged <= 4020 );
}

TEST_CASE( "utility_wind_turbine_backfill_over_long_elapsed", "[wind_turbine][vehicle]" )
{
    clear_map( 0, 9 );
    clear_avatar();
    map &here = get_map();

    const point_bub_ms conduit_xy( 35, 35 );
    build_tower_column( here, conduit_xy, true, true );

    const tripoint_bub_ms gen_pos( conduit_xy + point_rel_ms( 1, 0 ), 8 );
    const tripoint_bub_ms bat_pos( conduit_xy + point_rel_ms( 1, 0 ), 0 );
    REQUIRE( place_appliance( here, bat_pos, vpart_ap_test_storage_battery,
                              get_player_character(), empty_test_battery() ) );

    const optional_vpart_position gen_vp = here.veh_at( gen_pos );
    const optional_vpart_position grid_vp = here.veh_at( bat_pos );
    REQUIRE( gen_vp );
    REQUIRE( grid_vp );
    vehicle &gen_veh = gen_vp->vehicle();
    vehicle &ground_grid = grid_vp->vehicle();

    // 2 hours (> 10 minutes) triggers historical wind backfill via sum_conditions.
    // With windspeed_override = 10 mph, open wind at Z=8 is 50 mph -> 13.5 kW * 7200 s = 97200 kJ.
    {
        scoped_weather_override weather_clear( WEATHER_CLEAR );
        weather_clear.with_windspeed( 10 );
        gen_veh.last_update = calendar::turn;
        calendar::turn += 2_hours;
        gen_veh.update_time( here, calendar::turn );
        CHECK( ground_grid.battery_left( here ) == 97200 );
    }

    // Without windspeed_override, long catch-up integrates historical weather even if
    // instantaneous weather.windspeed happens to be 0 mph at the moment of return.
    get_weather().windspeed = 0;
    const int64_t before_historical = ground_grid.battery_left( here );
    gen_veh.last_update = calendar::turn;
    calendar::turn += 2_hours;
    gen_veh.update_time( here, calendar::turn );
    CHECK( ground_grid.battery_left( here ) > before_historical );
}

TEST_CASE( "wind_turbine_data_and_repair_construction", "[wind_turbine]" )
{
    REQUIRE( construction_constr_repair_wind_turbine_generator.is_valid() );
    const construction &con = construction_constr_repair_wind_turbine_generator.obj();
    CHECK( con.pre_terrain.count( furn_f_wind_turbine_generator_broken.str() ) == 1 );
    CHECK( con.required_skills.at( skill_mechanics ) == 5 );
    CHECK( con.required_skills.at( skill_electronics ) == 5 );

    const vpart_info &gen_info = vpart_ap_wind_turbine_generator.obj();
    CHECK( gen_info.has_flag( VPFLAG_WIND_TURBINE ) );
    CHECK( gen_info.has_flag( VPFLAG_UTILITY_WIND_TURBINE ) );
    CHECK( gen_info.has_flag( VPFLAG_CONDUIT_LINK ) );
    CHECK( gen_info.has_flag( "NO_UNINSTALL" ) );
    CHECK( gen_info.has_flag( "WALL_MOUNTED" ) );

    const vpart_info &sw_info = vpart_ap_wind_turbine_switchgear.obj();
    CHECK( sw_info.has_flag( VPFLAG_CONDUIT_LINK ) );
    CHECK( sw_info.has_flag( "SMASH_REMOVE" ) );
    CHECK( sw_info.has_flag( "WALL_MOUNTED" ) );
    CHECK_FALSE( sw_info.has_flag( "NO_UNINSTALL" ) );

    CHECK( furn_f_electrical_conduit.obj().has_flag( ter_furn_flag::TFLAG_POWER_CONDUIT ) );
    CHECK( furn_f_wind_turbine_switchgear.is_valid() );
    CHECK( vpart_appliance_from_item( itype_wind_turbine_switchgear ) ==
           vpart_ap_wind_turbine_switchgear );

    // Rotor assembly deconstructs into an xl_wind_turbine.
    const furn_t &rotor = furn_f_wind_turbine_rotor.obj();
    REQUIRE( rotor.deconstruct.has_value() );
    CHECK( item_group::group_contains_item( rotor.deconstruct->drop_group, itype_xl_wind_turbine ) );
}

TEST_CASE( "wind_turbine_mapgen_all_rotations_alignment", "[wind_turbine][mapgen]" )
{
    const point_abs_om om_point( 118, 118 );
    const std::vector<const overmap_special *> no_specials;
    overmap_special_batch empty_batch( om_point, no_specials );
    overmap_buffer.create_custom_overmap( om_point, empty_batch );
    overmap *om = overmap_buffer.get_existing( om_point );
    REQUIRE( om != nullptr );

    static const std::array<std::string, 4> dirs = { { "north", "east", "south", "west" } };
    for( size_t i = 0; i < dirs.size(); ++i ) {
        const std::string &dir = dirs[i];
        CAPTURE( dir );

        const tripoint_om_omt col( OMAPX / 2 + static_cast<int>( i ), OMAPY / 2, 0 );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 0 ),
                     oter_id( "wind_turbine_ground_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 1 ),
                     oter_id( "wind_turbine_pillar_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 2 ),
                     oter_id( "wind_turbine_pillar_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 3 ),
                     oter_id( "wind_turbine_pillar_platform_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 4 ),
                     oter_id( "wind_turbine_pillar_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 5 ),
                     oter_id( "wind_turbine_pillar_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 6 ),
                     oter_id( "wind_turbine_pillar_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 7 ),
                     oter_id( "wind_turbine_pillar_platform_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 8 ),
                     oter_id( "wind_turbine_nacelle_" + dir ) );
        om->ter_set( col + tripoint_rel_omt( 0, 0, 9 ),
                     oter_id( "wind_turbine_roof_" + dir ) );

        const tripoint_abs_omt where = om->global_base_point() +
                                       tripoint_rel_omt( col.x(), col.y(), 0 );
        smallmap sm;
        const std::string debug_msgs = capture_debugmsg_during( [&sm, &where]() {
            sm.generate( where, calendar::turn, false, true );
        } );
        CHECK( debug_msgs.empty() );

        std::optional<point_omt_ms> switchgear_xy;
        std::optional<point_omt_ms> broken_gen_xy;
        std::optional<point_omt_ms> rotor_xy;
        std::optional<point_omt_ms> ladder_z8_xy;

        for( int x = 0; x < SEEX * 2; ++x ) {
            for( int y = 0; y < SEEY * 2; ++y ) {
                if( sm.furn( tripoint_omt_ms( x, y, 0 ) ) == furn_f_wind_turbine_switchgear ) {
                    switchgear_xy = point_omt_ms( x, y );
                }
                if( sm.furn( tripoint_omt_ms( x, y, 8 ) ) == furn_f_wind_turbine_generator_broken ) {
                    broken_gen_xy = point_omt_ms( x, y );
                }
                if( sm.furn( tripoint_omt_ms( x, y, 8 ) ) == furn_f_wind_turbine_rotor ) {
                    rotor_xy = point_omt_ms( x, y );
                }
                if( sm.ter( tripoint_omt_ms( x, y, 8 ) ) == ter_t_ladder_up_down ) {
                    ladder_z8_xy = point_omt_ms( x, y );
                }
            }
        }

        REQUIRE( switchgear_xy.has_value() );
        REQUIRE( broken_gen_xy.has_value() );
        REQUIRE( rotor_xy.has_value() );
        REQUIRE( ladder_z8_xy.has_value() );

        // Continuous vertical electrical conduit directly above ground switchgear on Z=1..8.
        for( int z = 1; z <= 8; ++z ) {
            CAPTURE( z );
            CHECK( sm.furn( tripoint_omt_ms( *switchgear_xy, z ) ) == furn_f_electrical_conduit );
        }

        // Nacelle generator sits orthogonally adjacent to both the Z=8 conduit and ladder shaft.
        const point_rel_ms gen_to_conduit = *broken_gen_xy - *switchgear_xy;
        CHECK( std::abs( gen_to_conduit.x() ) + std::abs( gen_to_conduit.y() ) == 1 );
        const point_rel_ms gen_to_ladder = *broken_gen_xy - *ladder_z8_xy;
        CHECK( std::abs( gen_to_ladder.x() ) + std::abs( gen_to_ladder.y() ) == 1 );

        sm.delete_unmerged_submaps();
    }
}
