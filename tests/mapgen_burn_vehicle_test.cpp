#include <string>

#include "calendar.h"
#include "cata_catch.h"
#include "coordinates.h"
#include "debug.h"
#include "map.h"
#include "mapgen.h"
#include "mapgendata.h"
#include "overmapbuffer.h"
#include "point.h"
#include "type_id.h"
#include "units.h"
#include "vpart_position.h"

static const nested_mapgen_id nested_mapgen_1x1_burn( "1x1_burn" );

static const oter_str_id oter_field( "field" );

static const ter_str_id ter_t_carpet_green( "t_carpet_green" );

static const vproto_id vehicle_prototype_swivel_chair( "swivel_chair" );

// Burned ground in an office set fire to a carpet tile holding a swivel chair.  Burning bashes the
// tile until nothing bashable is left; the first bash destroyed the chair, but on a map other than
// the reality bubble (as every newly generated map is) the vehicle cache kept pointing at it, so
// each later bash hit the vanished chair instead of the carpet and generation never finished.
TEST_CASE( "burning_a_tile_under_a_vehicle_finishes", "[mapgen][vehicle]" )
{
    const tripoint_abs_omt omt( 61, 61, 0 );
    overmap_buffer.ter_set( omt, oter_field.id() );
    smallmap sm;
    sm.load( omt, false );
    map &m = *sm.cast_to_map();
    REQUIRE( &m != &reality_bubble() );

    const tripoint_bub_ms p( 12, 12, 0 );
    m.ter_set( p, ter_t_carpet_green );
    REQUIRE( m.add_vehicle( vehicle_prototype_swivel_chair, p, 0_degrees, 0, 0 ) != nullptr );
    REQUIRE( m.veh_at( p ) );

    const std::string messages = capture_debugmsg_during( [&]() {
        mapgendata md( omt, m, 0.0f, calendar::turn, nullptr );
        const auto &chunk = nested_mapgens[nested_mapgen_1x1_burn].funcs().pick();
        ( *chunk )->nest( md, tripoint_rel_ms( p.raw() ), "test" );
    } );

    CHECK( messages.empty() );
    CHECK_FALSE( m.veh_at( p ) );
    CHECK( m.ter( p ) != ter_t_carpet_green );
    CHECK_FALSE( m.is_bashable( p ) );
}
