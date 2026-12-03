#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "game.h"
#include "item.h"
#include "item_group.h"
#include "item_components.h"
#include "item_location.h"
#include "map.h"
#include "map_helpers.h"
#include "mapdata.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "point.h"
#include "recipe.h"
#include "sounds.h"
#include "type_id.h"
#include "units.h"
#include "veh_appliance.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"

static const ammotype ammo_battery( "battery" );

static const field_type_str_id field_fd_cold_air2( "fd_cold_air2" );

static const furn_str_id furn_f_compute_node( "f_compute_node" );

static const itype_id itype_battery( "battery" );
static const itype_id itype_compute_node( "compute_node" );
static const itype_id itype_compute_node_on( "compute_node_on" );
static const itype_id itype_compute_node_uncapped( "compute_node_uncapped" );
static const itype_id itype_compute_node_uncapped_on( "compute_node_uncapped_on" );
static const itype_id itype_compute_rack_4( "compute_rack_4" );
static const itype_id itype_compute_rack_4_on( "compute_rack_4_on" );
static const itype_id itype_compute_rack_8( "compute_rack_8" );
static const itype_id itype_compute_rack_8_on( "compute_rack_8_on" );
static const itype_id itype_gpu_rig( "gpu_rig" );
static const itype_id itype_gpu_rig_on( "gpu_rig_on" );
static const itype_id itype_software_lab_data( "software_lab_data" );
static const itype_id itype_spot_cooler_on( "spot_cooler_on" );
static const itype_id itype_test_storage_battery( "test_storage_battery" );

static const recipe_id recipe_compute_node_uncapped( "compute_node_uncapped" );
static const recipe_id recipe_scrap_test_compute_job( "scrap_test_compute_job" );

static const vpart_id vpart_ap_test_storage_battery( "ap_test_storage_battery" );

static tripoint_bub_ms machine_pos()
{
    return get_player_character().pos_bub() + tripoint_rel_ms( 2, 0, 0 );
}

static tripoint_bub_ms grid_battery_pos()
{
    return get_player_character().pos_bub() + tripoint_rel_ms( 1, 0, 0 );
}

// Clears the map, places a charged grid battery beside the player and a machine of @p type
// beside that, plugged into it by cable.  A machine with its own battery starts fully charged.
static item &place_machine( const itype_id &type, bool running )
{
    clear_map();
    clear_avatar();
    map &here = get_map();
    REQUIRE( place_appliance( here, grid_battery_pos(), vpart_ap_test_storage_battery,
                              get_player_character(), item( itype_test_storage_battery ) ) );
    item machine( type );
    if( machine.ammo_capacity( ammo_battery ) > 0 ) {
        machine.ammo_set( itype_battery );
    }
    item &placed = here.add_item( machine_pos(), machine );
    REQUIRE( placed.typeId() == type );
    REQUIRE( placed.link_to( here.veh_at( grid_battery_pos() ), link_state::automatic ).success() );
    placed.active = running;
    return placed;
}

// Places a powered machine of @p type and processes it for one turn.
// @return whether it made a sound.
static bool rack_makes_noise( const itype_id &type, bool running )
{
    item &placed = place_machine( type, running );
    sounds::reset_sounds();
    placed.process( get_map(), nullptr, machine_pos() );
    return !sounds::get_monster_sounds().first.empty();
}

TEST_CASE( "running_compute_racks_make_fan_noise", "[compute_rack][sound]" )
{
    CHECK_FALSE( rack_makes_noise( itype_compute_rack_4, false ) );
    CHECK( rack_makes_noise( itype_compute_rack_4_on, true ) );
    CHECK( rack_makes_noise( itype_compute_rack_8_on, true ) );
    CHECK( rack_makes_noise( itype_compute_node_on, true ) );
}

// Sets the outdoor temperature, with local temperature effects on, until the end of the scope.
class scoped_outdoor_temperature
{
    public:
        explicit scoped_outdoor_temperature( units::temperature t ) : old( get_weather().temperature ),
            old_new_game( g->new_game ) {
            // Local temperature effects (fires, hot and cold air) are skipped while g->new_game is set,
            // which the test harness does
            g->new_game = false;
            get_weather().temperature = t;
            get_weather().clear_temp_cache();
        }
        ~scoped_outdoor_temperature() {
            g->new_game = old_new_game;
            get_weather().temperature = old;
            get_weather().clear_temp_cache();
        }
        scoped_outdoor_temperature( const scoped_outdoor_temperature & ) = delete;
        scoped_outdoor_temperature &operator=( const scoped_outdoor_temperature & ) = delete;
    private:
        units::temperature old;
        bool old_new_game;
};

// Processes a running machine of @p running_type for one turn at @p outdoor_celsius.
// @return the type it ends up as.
static itype_id run_one_turn( const itype_id &running_type, float outdoor_celsius,
                              bool cold_air_alongside )
{
    item &placed = place_machine( running_type, true );
    map &here = get_map();
    if( cold_air_alongside ) {
        REQUIRE( here.add_field( machine_pos() + tripoint_rel_ms( 0, 1, 0 ), field_fd_cold_air2, 3 ) );
    }
    scoped_outdoor_temperature temperature( units::from_celsius( outdoor_celsius ) );
    placed.process( here, nullptr, machine_pos() );
    return placed.typeId();
}

TEST_CASE( "compute_machines_shut_down_when_their_intake_air_is_too_hot",
           "[compute_rack][thermal]" )
{
    const std::vector<std::pair<itype_id, itype_id>> machines = {
        { itype_compute_rack_4_on, itype_compute_rack_4 },
        { itype_compute_rack_8_on, itype_compute_rack_8 },
        { itype_compute_node_on, itype_compute_node },
        { itype_gpu_rig_on, itype_gpu_rig }
    };
    for( const std::pair<itype_id, itype_id> &machine : machines ) {
        CAPTURE( machine.first.str() );
        // Each machine immediately covers its tile and its neighbours with hot air (+20 F, about
        // +11 C), so the 35 C limit is reached at about 24 C outside.
        CHECK( run_one_turn( machine.first, 20.0f, false ) == machine.first );
        CHECK( run_one_turn( machine.first, 30.0f, false ) == machine.second );
        // A cooler's cold air (-20 F) on a neighbouring tile cancels the machine's own heat there
        CHECK( run_one_turn( machine.first, 30.0f, true ) == machine.first );
        CHECK( run_one_turn( machine.first, 40.0f, true ) == machine.second );
    }
}

TEST_CASE( "a_spot_cooler_keeps_a_rack_running_on_a_hot_day", "[compute_rack][thermal]" )
{
    item &rack = place_machine( itype_compute_rack_8_on, true );
    map &here = get_map();
    // A running spot cooler beside the rack, on the same grid
    const tripoint_bub_ms cooler_pos = machine_pos() + tripoint_rel_ms( 0, 1, 0 );
    item &cooler = here.add_item( cooler_pos, item( itype_spot_cooler_on ) );
    REQUIRE( cooler.link_to( here.veh_at( grid_battery_pos() ), link_state::automatic ).success() );
    cooler.active = true;
    scoped_outdoor_temperature temperature( units::from_celsius( 30.0f ) );
    cooler.process( here, nullptr, cooler_pos );
    REQUIRE( cooler.typeId() == itype_spot_cooler_on );
    // 30 C plus the rack's own 11 C would shut it down; the cooler's air cancels that heat beside it
    rack.process( here, nullptr, machine_pos() );
    CHECK( rack.typeId() == itype_compute_rack_8_on );
}

TEST_CASE( "dismantling_a_lab_compute_node_yields_it_with_its_files", "[compute_rack]" )
{
    const furn_t &node = furn_f_compute_node.obj();
    CHECK( node.has_flag( "EASY_DECONSTRUCT" ) );
    CHECK( node.move_str_req < 0 );
    REQUIRE( node.deconstruct );

    const std::vector<item> drops = item_group::items_from( node.deconstruct->drop_group,
                                    calendar::turn );
    REQUIRE( drops.size() == 1 );
    const item &dropped = drops.front();
    CHECK( dropped.typeId() == itype_compute_node );
    CHECK( dropped.weight() >= 100_kilogram );
    int lab_data = 0;
    for( const item *efile : dropped.efiles() ) {
        if( efile->typeId() == itype_software_lab_data ) {
            lab_data++;
        }
    }
    CHECK( lab_data == 1 );
}

struct cable_run {
    int drawn_from_grid;
    int own_charge_left;
    bool still_running;
};

// Runs a machine of @p type for @p turns while it is plugged into a grid battery.
static cable_run run_on_cable( const itype_id &type, int turns )
{
    item &placed = place_machine( type, true );
    map &here = get_map();
    scoped_outdoor_temperature temperature( units::from_celsius( 10.0f ) );
    vehicle &grid = here.veh_at( grid_battery_pos() )->vehicle();
    const int before = grid.connected_battery_power_level( here ).first;
    for( int i = 0; i < turns; i++ ) {
        calendar::turn += 1_turns;
        placed.process( here, nullptr, machine_pos() );
    }
    return { before - grid.connected_battery_power_level( here ).first, placed.ammo_remaining(),
             placed.typeId() == type };
}

TEST_CASE( "compute_machines_run_on_cable_power", "[compute_rack][power]" )
{
    SECTION( "the node has no battery and draws its full 3 kW from the grid" ) {
        const cable_run run = run_on_cable( itype_compute_node_on, 100 );
        CHECK( run.still_running );
        CHECK( run.drawn_from_grid == 300 );
    }
    SECTION( "the GPU rig has no battery and draws its 3.5 kW from the grid" ) {
        const cable_run run = run_on_cable( itype_gpu_rig_on, 100 );
        CHECK( run.still_running );
        CHECK( run.drawn_from_grid == 350 );
    }
    SECTION( "the spot cooler has no battery and draws its 1 kW from the grid" ) {
        const cable_run run = run_on_cable( itype_spot_cooler_on, 100 );
        CHECK( run.still_running );
        CHECK( run.drawn_from_grid == 100 );
    }
    SECTION( "the racks' cables keep their batteries topped up" ) {
        for( const itype_id &rack : {
                 itype_compute_rack_4_on, itype_compute_rack_8_on
             } ) {
            CAPTURE( rack.str() );
            const int capacity = item( rack ).ammo_capacity( ammo_battery );
            const cable_run run = run_on_cable( rack, 600 );
            CHECK( run.still_running );
            CHECK( run.own_charge_left > capacity * 9 / 10 );
        }
    }
}

TEST_CASE( "the_uncapped_node_draws_about_8_kW_and_needs_cooling",
           "[compute_rack][power][thermal]" )
{
    SECTION( "on cable in the cold it draws 8 kJ per turn" ) {
        cable_run run;
        {
            item &placed = place_machine( itype_compute_node_uncapped_on, true );
            map &here = get_map();
            scoped_outdoor_temperature temperature( units::from_celsius( -10.0f ) );
            vehicle &grid = here.veh_at( grid_battery_pos() )->vehicle();
            const int before = grid.connected_battery_power_level( here ).first;
            for( int i = 0; i < 50; i++ ) {
                calendar::turn += 1_turns;
                placed.process( here, nullptr, machine_pos() );
            }
            run = { before - grid.connected_battery_power_level( here ).first, 0,
                    placed.typeId() == itype_compute_node_uncapped_on
                  };
        }
        CHECK( run.still_running );
        CHECK( run.drawn_from_grid == 400 );
    }
    SECTION( "its own heat (+70 F) outruns a single cooler unless the air starts cold" ) {
        // 0 C + 38.9 C of its own heat is over the 35 C limit
        CHECK( run_one_turn( itype_compute_node_uncapped_on, 0.0f, false ) == itype_compute_node_uncapped );
        // A cooler's -11.1 C beside it brings the intake to 27.8 C
        CHECK( run_one_turn( itype_compute_node_uncapped_on, 0.0f,
                             true ) == itype_compute_node_uncapped_on );
        // At 10 C, even with the cooler, the intake is 37.8 C
        CHECK( run_one_turn( itype_compute_node_uncapped_on, 10.0f, true ) == itype_compute_node_uncapped );
    }
}

// Crafting speed for a COMPUTE_SPEED job with only @p machine nearby (none if null).
static float compute_job_speed( const itype_id &machine )
{
    clear_map();
    clear_avatar();
    set_time_to_day();
    Character &you = get_player_character();
    if( !machine.is_null() ) {
        get_map().add_item( you.pos_bub() + tripoint_rel_ms( 1, 0, 0 ), item( machine ) );
    }
    you.invalidate_crafting_inventory();
    return you.crafting_speed_multiplier( *recipe_scrap_test_compute_job );
}

TEST_CASE( "compute_jobs_run_faster_on_faster_machines", "[compute_rack][crafting]" )
{
    const float rack_4 = compute_job_speed( itype_compute_rack_4_on );
    REQUIRE( rack_4 > 0.0f );
    CHECK( compute_job_speed( itype_id::NULL_ID() ) == Approx( rack_4 ) );
    CHECK( compute_job_speed( itype_compute_rack_8_on ) == Approx( rack_4 * 2 ) );
    CHECK( compute_job_speed( itype_gpu_rig_on ) == Approx( rack_4 * 4 ) );
    CHECK( compute_job_speed( itype_compute_node_on ) == Approx( rack_4 * 10 ) );
    CHECK( compute_job_speed( itype_compute_node_uncapped_on ) == Approx( rack_4 * 30 ) );
    // A switched-off machine does not count
    CHECK( compute_job_speed( itype_compute_node_uncapped ) == Approx( rack_4 ) );
}

TEST_CASE( "lifting_the_node_power_cap_keeps_its_files", "[compute_rack][efile]" )
{
    clear_map();
    clear_avatar();
    Character &you = get_player_character();
    item node( itype_compute_node );
    REQUIRE( node.put_in( item( itype_software_lab_data ), pocket_type::E_FILE_STORAGE ).success() );
    item_components used;
    used.add( node );
    item craft( &*recipe_compute_node_uncapped, 1, used, {} );
    REQUIRE( craft.is_craft() );
    you.complete_craft( craft, you.pos_bub() );

    int found = 0;
    for( const item &it : get_map().i_at( you.pos_bub() ) ) {
        if( it.typeId() == itype_compute_node_uncapped ) {
            found++;
            CHECK( it.efiles().size() == 1 );
        }
    }
    CHECK( found == 1 );
}
