#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "item.h"
#include "map.h"
#include "map_helpers.h"
#include "player_helpers.h"
#include "point.h"
#include "sounds.h"
#include "type_id.h"

static const itype_id itype_battery( "battery" );
static const itype_id itype_compute_rack_4( "compute_rack_4" );
static const itype_id itype_compute_rack_4_on( "compute_rack_4_on" );
static const itype_id itype_compute_rack_8_on( "compute_rack_8_on" );

// Places a charged rack of @p type near the player and processes it for one turn.
// @return whether it made a sound.
static bool rack_makes_noise( const itype_id &type, bool running )
{
    clear_map();
    clear_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = get_player_character().pos_bub() + tripoint_rel_ms( 2, 0, 0 );
    item rack( type );
    rack.ammo_set( itype_battery );
    REQUIRE( rack.ammo_remaining() > 0 );
    item &placed = here.add_item( pos, rack );
    REQUIRE( placed.typeId() == type );
    placed.active = running;

    sounds::reset_sounds();
    placed.process( here, nullptr, pos );
    return !sounds::get_monster_sounds().first.empty();
}

TEST_CASE( "running_compute_racks_make_fan_noise", "[compute_rack][sound]" )
{
    CHECK_FALSE( rack_makes_noise( itype_compute_rack_4, false ) );
    CHECK( rack_makes_noise( itype_compute_rack_4_on, true ) );
    CHECK( rack_makes_noise( itype_compute_rack_8_on, true ) );
}
