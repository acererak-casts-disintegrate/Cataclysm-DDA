#include <string>
#include <tuple>

#include "calendar.h"
#include "cata_catch.h"
#include "coordinates.h"
#include "debug.h"
#include "map.h"
#include "map_helpers.h"
#include "mapdata.h"
#include "mapgen.h"
#include "mapgendata.h"
#include "point.h"
#include "type_id.h"

static const furn_str_id furn_f_bench( "f_bench" );
static const furn_str_id furn_f_rubble( "f_rubble" );

static const nested_mapgen_id
nested_mapgen_test_dismantle_furniture_under_terrain( "test_dismantle_furniture_under_terrain" );

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_floor( "t_floor" );

// Craters set terrain with DISMANTLE_FURNITURE_BEFORE_PLACING_TERRAIN over their own rubble,
// which can be neither deconstructed nor bashed, and raised an error on every such tile.
// Dismantling must still take apart what it can and leave the rest without an error.
TEST_CASE( "dismantling_keeps_furniture_it_cannot_dismantle", "[mapgen]" )
{
    clear_map();
    map &here = get_map();
    const tripoint_bub_ms rubble_pos( 60, 60, 0 );
    const tripoint_bub_ms bench_pos = rubble_pos + point_rel_ms::east;
    const tripoint_bub_ms empty_pos = bench_pos + point_rel_ms::east;
    for( const tripoint_bub_ms &p : {
             rubble_pos, bench_pos, empty_pos
         } ) {
        here.ter_set( p, ter_t_floor );
        here.i_clear( p );
    }
    here.furn_set( rubble_pos, furn_f_rubble );
    here.furn_set( bench_pos, furn_f_bench );
    REQUIRE( here.i_at( bench_pos ).empty() );

    tripoint_abs_omt omt;
    point_omt_ms in_omt;
    std::tie( omt, in_omt ) = project_remain<coords::omt>( here.get_abs( rubble_pos ) );
    const std::string messages = capture_debugmsg_during( [&]() {
        tinymap tm;
        tm.load( omt, true );
        mapgendata md( omt, *tm.cast_to_map(), 0.0f, calendar::turn, nullptr );
        const auto &chunk =
            nested_mapgens[nested_mapgen_test_dismantle_furniture_under_terrain].funcs().pick();
        ( *chunk )->nest( md, tripoint_rel_ms( rebase_rel( in_omt ), 0 ), "test" );
    } );

    CHECK( messages.empty() );
    CHECK( here.ter( rubble_pos ) == ter_t_dirt );
    CHECK( here.furn( rubble_pos ) == furn_f_rubble );
    CHECK( here.ter( bench_pos ) == ter_t_dirt );
    CHECK( here.furn( bench_pos ) == furn_str_id::NULL_ID() );
    CHECK_FALSE( here.i_at( bench_pos ).empty() );
    CHECK( here.ter( empty_pos ) == ter_t_dirt );
}
