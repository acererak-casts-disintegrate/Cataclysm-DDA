#include <cstdlib>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "calendar.h"
#include "cata_catch.h"
#include "city.h"
#include "coordinates.h"
#include "debug.h"
#include "map.h"
#include "map_scale_constants.h"
#include "omdata.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "point.h"
#include "type_id.h"

static const oter_str_id oter_field( "field" );
static const oter_str_id oter_open_air( "open_air" );
static const oter_str_id oter_solid_earth( "solid_earth" );

static int sweep_env_int( const char *name, int fallback )
{
    const char *value = std::getenv( name );
    return value == nullptr ? fallback : std::atoi( value );
}

// SWEEP_ONLY may list several comma-separated parts of ids.
static bool sweep_matches( const char *only, const std::string &id )
{
    if( only == nullptr ) {
        return true;
    }
    std::string rest = only;
    while( !rest.empty() ) {
        const size_t comma = rest.find( ',' );
        const std::string part = rest.substr( 0, comma );
        if( !part.empty() && id.find( part ) != std::string::npos ) {
            return true;
        }
        if( comma == std::string::npos ) {
            break;
        }
        rest = rest.substr( comma + 1 );
    }
    return false;
}

static std::string sweep_one_line( std::string text )
{
    for( char &c : text ) {
        if( c == '\n' || c == '\r' || c == '\t' ) {
            c = ' ';
        }
    }
    return text;
}

// Hidden diagnostic, not a regression test.  It places every overmap special on a fresh
// overmap SWEEP_N times (default 10), generates each of its map columns without saving them,
// then does the same for overmap terrains no special placed, and appends every debug message
// to SWEEP_OUT (default mapgen_sweep.tsv), one line per generated column.  Use it to find
// mapgen problems that only show up for some rolls, such as nested chunks that set terrain on
// items or furniture their host placed first.  SWEEP_PHASE=specials or terrain runs one phase;
// SWEEP_START skips that many entries of it, to resume after a crash; SWEEP_ONLY limits it to
// ids containing any of its comma-separated parts.
TEST_CASE( "mapgen_debugmsg_sweep", "[.][mapgen_sweep]" )
{
    const int iterations = sweep_env_int( "SWEEP_N", 10 );
    const int start = sweep_env_int( "SWEEP_START", 0 );
    const char *only = std::getenv( "SWEEP_ONLY" );
    const char *phase_env = std::getenv( "SWEEP_PHASE" );
    const std::string phase = phase_env == nullptr ? "" : phase_env;
    const bool run_specials = phase.empty() || phase == "specials";
    const bool run_terrain = phase.empty() || phase == "terrain";
    const char *out_path = std::getenv( "SWEEP_OUT" );
    std::ofstream out( out_path == nullptr ? "mapgen_sweep.tsv" : out_path, std::ios::app );
    REQUIRE( out.good() );

    const point_abs_om om_point( 117, 117 );
    const std::vector<const overmap_special *> no_specials;
    overmap_special_batch empty_batch( om_point, no_specials );
    overmap_buffer.create_custom_overmap( om_point, empty_batch );
    overmap *om = overmap_buffer.get_existing( om_point );
    REQUIRE( om != nullptr );

    const tripoint_om_omt centre( OMAPX / 2, OMAPY / 2, 0 );
    const city no_city;
    const int reset_radius = 15;

    const auto reset_area = [&]() {
        om->clear_overmap_special_placements();
        om->clear_mon_groups();
        for( int x = -reset_radius; x <= reset_radius; ++x ) {
            for( int y = -reset_radius; y <= reset_radius; ++y ) {
                for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                    const oter_str_id &ter = z > 0 ? oter_open_air : z == 0 ? oter_field : oter_solid_earth;
                    om->ter_set( tripoint_om_omt( centre.x() + x, centre.y() + y, z ), ter.id() );
                }
            }
        }
    };

    const auto generate_columns = [&]( const std::string & kind, const std::string & id,
    const std::vector<tripoint_om_omt> &omts, int iteration ) {
        std::set<point_om_omt> columns;
        for( const tripoint_om_omt &p : omts ) {
            columns.insert( p.xy() );
        }
        for( const point_om_omt &column : columns ) {
            const tripoint_abs_omt where = om->global_base_point() +
                                           tripoint_rel_omt( column.x(), column.y(), 0 );
            const std::string messages = capture_debugmsg_during( [&where]() {
                smallmap tm;
                tm.generate( where, calendar::turn, false, true );
                tm.delete_unmerged_submaps();
            } );
            if( !messages.empty() ) {
                out << kind << '\t' << id << '\t'
                    << om->ter( tripoint_om_omt( column, 0 ) ).id().str() << '\t'
                    << iteration << '\t' << sweep_one_line( messages ) << '\n';
            }
        }
        out.flush();
    };

    std::set<oter_type_str_id> placed_types;
    const std::vector<overmap_special> &specials = overmap_specials::get_all();
    for( size_t i = 0; i < specials.size(); ++i ) {
        const overmap_special &special = specials[i];
        const bool sweep_this = run_specials && static_cast<int>( i ) >= start &&
                                sweep_matches( only, special.id.str() );
        if( !sweep_this && !run_terrain ) {
            continue;
        }
        const int tries = sweep_this ? iterations : 1;
        for( int iteration = 0; iteration < tries; ++iteration ) {
            reset_area();
            std::vector<tripoint_om_omt> placed;
            const std::string placement_messages = capture_debugmsg_during( [&]() {
                placed = om->place_special( special, centre, om_direction::type::north, no_city, false,
                                            true );
            } );
            if( placed.empty() ) {
                if( sweep_this ) {
                    out << "unplaced\t" << special.id.str() << "\t\t" << iteration << '\t'
                        << sweep_one_line( placement_messages ) << '\n';
                }
                break;
            }
            for( const tripoint_om_omt &p : placed ) {
                placed_types.insert( om->ter( p )->get_type_id() );
            }
            if( sweep_this ) {
                generate_columns( "special", special.id.str(), placed, iteration );
            }
        }
        if( sweep_this ) {
            out << "done\tspecial\t" << i << '\t' << special.id.str() << '\n';
            out.flush();
        }
    }

    if( !run_terrain ) {
        return;
    }
    std::set<oter_type_str_id> loose_done;
    int loose_index = -1;
    for( const oter_t &ter : overmap_terrains::get_all() ) {
        const oter_type_str_id type = ter.get_type_id();
        if( placed_types.count( type ) != 0 || !loose_done.insert( type ).second ) {
            continue;
        }
        ++loose_index;
        if( ( !phase.empty() && loose_index < start ) ||
            !sweep_matches( only, type.str() ) ) {
            continue;
        }
        for( int iteration = 0; iteration < iterations; ++iteration ) {
            reset_area();
            om->ter_set( centre, ter.id.id() );
            generate_columns( "terrain", type.str(), { centre }, iteration );
        }
        out << "done\tterrain\t" << loose_index << '\t' << type.str() << '\n';
        out.flush();
    }
}
