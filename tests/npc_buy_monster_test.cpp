#include "avatar.h"
#include "cata_catch.h"
#include "coordinates.h"
#include "faction.h"
#include "game.h"
#include "map.h"
#include "map_helpers.h"
#include "mtype.h"
#include "monster.h"
#include "npc.h"
#include "npc_opinion.h"
#include "player_helpers.h"
#include "point.h"
#include "talker.h"
#include "translation.h"
#include "type_id.h"

static const mtype_id mon_dog( "mon_dog" );

static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_wall( "t_wall" );

static int count_monsters( const mtype_id &id )
{
    int n = 0;
    for( monster &mon : g->all_monsters() ) {
        if( mon.type->id == id ) {
            n++;
        }
    }
    return n;
}

static npc &place_test_seller()
{
    const string_id<npc_template> test_talker( "test_talker" );
    const character_id model_id = get_map().place_npc( point_bub_ms( 25, 25 ), test_talker );
    g->load_npcs();

    npc *seller = g->find_npc( model_id );
    REQUIRE( seller != nullptr );
    return *seller;
}

static void wall_in( const tripoint_bub_ms &center, int radius )
{
    map &here = get_map();
    for( int dx = -radius; dx <= radius; dx++ ) {
        for( int dy = -radius; dy <= radius; dy++ ) {
            if( dx == 0 && dy == 0 ) {
                continue;
            }
            here.ter_set( center + tripoint( dx, dy, 0 ), ter_t_wall );
        }
    }
}

static bool try_buy_dog( npc &seller, int cost, int count )
{
    std::unique_ptr<talker> buyer = get_talker_for( get_avatar() );
    std::unique_ptr<talker> seller_talker = get_talker_for( seller );
    return buyer->buy_monster( *seller_talker, mon_dog, cost, count, true, translation() );
}

TEST_CASE( "u_buy_monster_refunds_when_pet_cannot_spawn", "[npc_talk]" )
{
    map &here = get_map();
    clear_avatar();
    // NPCs first: one left aboard a vehicle by an earlier test can't unboard once it is gone
    clear_npcs();
    clear_vehicles();
    clear_map();

    avatar &player_character = get_avatar();
    const tripoint_bub_ms test_origin( 15, 15, 0 );
    player_character.setpos( here, test_origin );

    g->faction_manager_ptr->create_if_needed();
    npc &seller = place_test_seller();

    const int price = 5000;
    seller.op_of_u.owed = price;

    SECTION( "succeeds and charges credit when there is room" ) {
        REQUIRE( count_monsters( mon_dog ) == 0 );
        REQUIRE( try_buy_dog( seller, price, 1 ) );
        CHECK( seller.op_of_u.owed == 0 );
        CHECK( count_monsters( mon_dog ) == 1 );
    }

    SECTION( "does not charge or claim success when there is no room" ) {
        wall_in( player_character.pos_bub(), 4 );
        REQUIRE( count_monsters( mon_dog ) == 0 );
        REQUIRE_FALSE( try_buy_dog( seller, price, 1 ) );
        CHECK( seller.op_of_u.owed == price );
        CHECK( count_monsters( mon_dog ) == 0 );
    }

    SECTION( "all-or-nothing for a count greater than one" ) {
        // Leave exactly one open tile in the placement radius, so the first
        // dog can spawn but the second cannot.
        wall_in( player_character.pos_bub(), 4 );
        here.ter_set( test_origin + tripoint( 1, 0, 0 ), ter_t_grass );
        seller.op_of_u.owed = price * 2;
        REQUIRE( count_monsters( mon_dog ) == 0 );
        REQUIRE_FALSE( try_buy_dog( seller, price * 2, 2 ) );
        CHECK( seller.op_of_u.owed == price * 2 );
        CHECK( count_monsters( mon_dog ) == 0 );
    }
}
