#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "map.h"
#include "map_helpers.h"
#include "player_activity.h"
#include "player_helpers.h"
#include "type_id.h"
#include "units.h"
#include "veh_interact.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "vpart_range.h"

static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );

static const proficiency_id proficiency_prof_aircraft_mechanic( "prof_aircraft_mechanic" );

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

static const vproto_id vehicle_prototype_SmallFlier2( "SmallFlier2" );

// Finishes the vehicle menu's removal of a part, without the menu.
static void finish_removal( map &here, vehicle &veh, const int part_index, avatar &you )
{
    const vehicle_part &vp = veh.part( part_index );
    const tripoint_abs_ms pos = veh.abs_part_pos( vp );
    you.assign_activity( ACT_VEHICLE, 1, static_cast<int>( 'o' ) );
    you.activity.values = { pos.x(), pos.y(), 0, 0, vp.mount.x(), vp.mount.y(), part_index };
    you.activity.str_values = { vp.info().id.str(), vp.variant };
    veh_interact::complete_vehicle( here, you );
    you.activity.set_to_null();
}

TEST_CASE( "aircraft_mechanic_makes_a_grounded_helicopter_airworthy", "[vehicle][aircraft]" )
{
    const bool trained = GENERATE( true, false );
    const bool other_part_broken = GENERATE( true, false );
    CAPTURE( trained, other_part_broken );

    clear_avatar();
    clear_map_and_put_player_underground();
    map &here = get_map();
    avatar &you = get_avatar();
    // Stands in for the tools the work needs.
    you.toggle_trait( trait_DEBUG_HS );
    if( trained ) {
        you.add_proficiency( proficiency_prof_aircraft_mechanic, true );
    }
    REQUIRE( you.has_proficiency( proficiency_prof_aircraft_mechanic ) == trained );

    const tripoint_bub_ms veh_pos( 60, 60, 0 );
    you.setpos( here, veh_pos + tripoint_rel_ms::west );
    vehicle *veh = here.add_vehicle( vehicle_prototype_SmallFlier2, veh_pos, 0_degrees, 0, 0 );
    REQUIRE( veh != nullptr );
    REQUIRE_FALSE( veh->rotors.empty() );
    REQUIRE( veh->is_flyable() );

    std::vector<int> seatbelts;
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( vpr.info().has_flag( "SEATBELT" ) ) {
            seatbelts.push_back( vpr.part_index() );
        }
    }
    REQUIRE( seatbelts.size() == 1 );
    if( other_part_broken ) {
        const std::vector<int> batteries = veh->batteries;
        REQUIRE_FALSE( batteries.empty() );
        veh->set_hp( veh->part( batteries.front() ), 0, false );
        REQUIRE( veh->part( batteries.front() ).is_broken() );
    }
    veh->set_flyable( false );

    const int parts_before = veh->part_count_real();
    finish_removal( here, *veh, seatbelts.front(), you );

    REQUIRE( veh->part_count_real() == parts_before - 1 );
    CHECK( veh->is_flyable() == ( trained && !other_part_broken ) );
}

TEST_CASE( "helicopter_rotors_can_be_fitted_and_recovered", "[vehicle][aircraft]" )
{
    int rotors = 0;
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        // Only the rotors that need a trained mechanic; mods may add others that anyone can fit.
        if( !vpi.has_flag( VPFLAG_ROTOR ) || !vpi.has_flag( "AIRFRAME_MECHANIC" ) ) {
            continue;
        }
        CAPTURE( vpi.id );
        rotors++;
        CHECK_FALSE( vpi.has_flag( "NO_INSTALL_PLAYER" ) );
        CHECK_FALSE( vpi.has_flag( "SMASH_REMOVE" ) );
        CHECK_FALSE( vpi.install_requirements().is_empty() );
        CHECK_FALSE( vpi.install_skills.empty() );
        CHECK( vpi.is_repairable() );
    }
    CHECK( rotors > 0 );
}
