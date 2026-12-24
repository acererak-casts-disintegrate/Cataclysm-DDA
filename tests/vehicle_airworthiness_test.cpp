#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "coordinates.h"
#include "item.h"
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

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_screwdriver( "screwdriver" );
static const itype_id itype_seatbelt( "seatbelt" );

static const proficiency_id proficiency_prof_aircraft_mechanic( "prof_aircraft_mechanic" );

static const vpart_id vpart_seatbelt( "seatbelt" );

static const vproto_id vehicle_prototype_SmallFlier2( "SmallFlier2" );

// Finishes one of the vehicle menu's jobs on a part, without the menu.
static void finish_vehicle_work( map &here, vehicle &veh, const char job, const point_rel_ms &mount,
                                 const vpart_id &part_id, const int part_index, avatar &you )
{
    const tripoint_abs_ms pos = veh.pos_abs();
    you.assign_activity( ACT_VEHICLE, 1, static_cast<int>( job ) );
    you.activity.values = { pos.x(), pos.y(), 0, 0, mount.x(), mount.y(), part_index };
    you.activity.str_values = { part_id.str(), "" };
    veh_interact::complete_vehicle( here, you );
    you.activity.set_to_null();
}

TEST_CASE( "aircraft_mechanic_makes_a_grounded_helicopter_airworthy", "[vehicle][aircraft]" )
{
    const bool trained = GENERATE( true, false );
    const bool other_part_broken = GENERATE( true, false );
    // Removal, installation and repair, as the vehicle menu names them.
    const char job = GENERATE( 'o', 'i', 'r' );
    const bool has_spare = GENERATE( true, false );
    CAPTURE( trained, other_part_broken, job, has_spare );

    clear_avatar();
    clear_map_and_put_player_underground();
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    map &here = get_map();
    avatar &you = get_avatar();
    if( trained ) {
        you.add_proficiency( proficiency_prof_aircraft_mechanic, true );
    }
    REQUIRE( you.has_proficiency( proficiency_prof_aircraft_mechanic ) == trained );
    REQUIRE( you.wear_item( item( itype_backpack ), false ) );
    you.i_add( item( itype_screwdriver ) );
    if( has_spare ) {
        you.i_add( item( itype_seatbelt ) );
    }

    const tripoint_bub_ms veh_pos( 60, 60, 0 );
    you.setpos( here, veh_pos + tripoint_rel_ms::west );
    vehicle *veh = here.add_vehicle( vehicle_prototype_SmallFlier2, veh_pos, 0_degrees, 0, 0 );
    REQUIRE( veh != nullptr );
    REQUIRE_FALSE( veh->rotors.empty() );
    REQUIRE( veh->is_flyable() );

    std::vector<int> seatbelts;
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( vpr.info().id == vpart_seatbelt ) {
            seatbelts.push_back( vpr.part_index() );
        }
    }
    REQUIRE( seatbelts.size() == 1 );
    const int seatbelt = seatbelts.front();
    const point_rel_ms mount = veh->part( seatbelt ).mount;
    if( job == 'i' ) {
        veh->remove_part( veh->part( seatbelt ) );
        veh->part_removal_cleanup( here );
    } else if( job == 'r' ) {
        veh->set_hp( veh->part( seatbelt ), 0, false );
        REQUIRE( veh->part( seatbelt ).is_broken() );
    }
    if( other_part_broken ) {
        const std::vector<int> batteries = veh->batteries;
        REQUIRE_FALSE( batteries.empty() );
        veh->set_hp( veh->part( batteries.front() ), 0, false );
        REQUIRE( veh->part( batteries.front() ).is_broken() );
    }
    veh->set_flyable( false );

    finish_vehicle_work( here, *veh, job, mount, vpart_seatbelt, seatbelt, you );

    // Fitting a seatbelt takes a seatbelt; taking one off does not.
    const bool work_done = job == 'o' || has_spare;
    const bool seatbelt_fitted = veh->part_with_feature( mount, "SEATBELT", true ) >= 0;
    REQUIRE( seatbelt_fitted == ( job != 'o' && has_spare ) );
    CHECK( veh->is_flyable() == ( work_done && trained && !other_part_broken ) );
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
