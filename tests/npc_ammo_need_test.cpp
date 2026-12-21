#include <algorithm>
#include <vector>

#include "calendar.h"
#include "cata_catch.h"
#include "item.h"
#include "map_helpers.h"
#include "npc.h"
#include "player_helpers.h"
#include "type_id.h"

static const itype_id itype_test_glock( "test_glock" );
static const itype_id itype_test_knife_combat( "test_knife_combat" );

static bool needs_ammo( const npc &guy )
{
    return std::find( guy.needs.begin(), guy.needs.end(), need_ammo ) != guy.needs.end();
}

TEST_CASE( "npc_with_a_firearm_and_no_spare_rounds_needs_ammo", "[npc]" )
{
    clear_map();
    clear_npcs();
    npc &guy = spawn_npc( { 50, 50 }, "test_talker" );
    clear_character( guy );

    SECTION( "unloaded handgun and no spare rounds" ) {
        item gun( itype_test_glock, calendar::turn_zero );
        REQUIRE( guy.wield( gun ) );
        guy.decide_needs();
        REQUIRE( !guy.needs.empty() );
        CHECK( guy.needs.front() == need_ammo );
    }

    SECTION( "melee weapon" ) {
        item knife( itype_test_knife_combat, calendar::turn_zero );
        REQUIRE( guy.wield( knife ) );
        guy.decide_needs();
        CHECK_FALSE( needs_ammo( guy ) );
    }
    clear_npcs();
}
