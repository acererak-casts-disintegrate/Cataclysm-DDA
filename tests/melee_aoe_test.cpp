#include <string>
#include <utility>

#include "avatar.h"
#include "cata_catch.h"
#include "coordinates.h"
#include "map_helpers.h"
#include "messages.h"
#include "monster.h"
#include "player_helpers.h"
#include "point.h"
#include "type_id.h"

static const efftype_id effect_hit_by_player( "hit_by_player" );

static const matec_id tec_IMPALE( "IMPALE" );

static const skill_id skill_melee( "melee" );
static const skill_id skill_unarmed( "unarmed" );

static bool message_contains( const std::string &snippet )
{
    for( const std::pair<std::string, std::string> &msg : Messages::recent_messages( 0 ) ) {
        if( msg.second.find( snippet ) != std::string::npos ) {
            return true;
        }
    }
    return false;
}

static void setup_impale_attacker( avatar &player )
{
    clear_map();
    clear_avatar();
    // clear_avatar places the character at (60, 60, 0) with full stamina.
    player.set_moves( 1000 );
    // High skill / dex so a forced IMPALE actually lands; the technique
    // (and its AoE follow-up) is only applied when the primary hit succeeds.
    player.set_skill_level( skill_melee, 10 );
    player.set_skill_level( skill_unarmed, 10 );
    player.dex_max = 20;
    player.set_dex_bonus( 0 );
}

// Forced IMPALE skips pick_technique, so it does not check that a secondary
// AoE target exists.  The follow-up used to call melee_attack, which returns
// early for a null or non-adjacent target; after switching to
// melee_attack_abstract a missing guard would dereference nullptr.
TEST_CASE( "impale_aoe_with_no_secondary_target_does_not_crash", "[melee][technique][impale]" )
{
    avatar &player = get_avatar();
    setup_impale_attacker( player );

    const tripoint_bub_ms player_pos = player.pos_bub();
    monster &front = spawn_test_monster( "mon_zombie", player_pos + tripoint::east );
    REQUIRE( front.pos_bub() == player_pos + tripoint::east );

    const bool attacked = player.melee_attack( front, true, tec_IMPALE );
    CHECK( attacked );
    CHECK( front.has_effect( effect_hit_by_player ) );
}

// Keep retrying until the primary attack hits; a miss never reaches
// perform_technique, so the pierce-through would not run.
static bool force_impale_until_primary_hits( avatar &player, monster &front )
{
    for( int i = 0; i < 50; i++ ) {
        player.set_moves( 1000 );
        player.set_stamina( player.get_stamina_max() );
        Messages::clear_messages();
        if( player.melee_attack( front, true, tec_IMPALE ) &&
            message_contains( "pierce straight through" ) ) {
            return true;
        }
    }
    return false;
}

TEST_CASE( "impale_aoe_attacks_one_creature_behind_the_target", "[melee][technique][impale]" )
{
    avatar &player = get_avatar();
    setup_impale_attacker( player );

    const tripoint_bub_ms player_pos = player.pos_bub();
    monster &front = spawn_test_monster( "mon_zombie", player_pos + tripoint::east );
    monster &back = spawn_test_monster( "mon_zombie", player_pos + tripoint( 2, 0, 0 ) );
    REQUIRE( front.pos_bub() == player_pos + tripoint::east );
    REQUIRE( back.pos_bub() == player_pos + tripoint( 2, 0, 0 ) );

    REQUIRE( force_impale_until_primary_hits( player, front ) );
    CHECK( front.has_effect( effect_hit_by_player ) );
    CHECK( back.has_effect( effect_hit_by_player ) );
    CHECK( message_contains( "1 enemy hit!" ) );
}

// The "right" tile used -offset_b instead of -offset_a, which was wrong in
// every direction except due east and west.  For a southward attack the typo
// tile is east of the attacker; for southeast it is two tiles east.
TEST_CASE( "impale_aoe_hits_behind_not_a_tile_beside_the_attacker",
           "[melee][technique][impale]" )
{
    avatar &player = get_avatar();

    struct impale_dir {
        const char *name;
        tripoint front_off;
        tripoint behind_off;
        tripoint typo_off;
        tripoint beside_off; // may equal typo_off
    };
    const impale_dir cases[] = {
        { "south", tripoint::south, tripoint( 0, 2, 0 ), tripoint::east, tripoint::east },
        {
            "southeast", tripoint::south_east, tripoint( 2, 2, 0 ), tripoint( 2, 0, 0 ),
            tripoint::east
        }
    };

    for( const impale_dir &dir : cases ) {
        SECTION( dir.name ) {
            setup_impale_attacker( player );
            const tripoint_bub_ms player_pos = player.pos_bub();
            monster &front = spawn_test_monster( "mon_zombie", player_pos + dir.front_off );
            monster &back = spawn_test_monster( "mon_zombie", player_pos + dir.behind_off );
            monster &typo = spawn_test_monster( "mon_zombie", player_pos + dir.typo_off );
            monster *beside = &typo;
            if( dir.beside_off != dir.typo_off ) {
                beside = &spawn_test_monster( "mon_zombie", player_pos + dir.beside_off );
            }
            REQUIRE( front.pos_bub() == player_pos + dir.front_off );
            REQUIRE( back.pos_bub() == player_pos + dir.behind_off );

            REQUIRE( force_impale_until_primary_hits( player, front ) );
            CHECK( front.has_effect( effect_hit_by_player ) );
            CHECK( back.has_effect( effect_hit_by_player ) );
            CHECK( !typo.has_effect( effect_hit_by_player ) );
            CHECK( !beside->has_effect( effect_hit_by_player ) );
        }
    }
}

// When the only secondary is on the correct "right" tile, that creature is
// the one pierced.  Before the offset typo was fixed, a south or southeast
// attack would not consider that tile at all.
TEST_CASE( "impale_aoe_hits_the_correct_right_tile", "[melee][technique][impale]" )
{
    avatar &player = get_avatar();

    struct impale_dir {
        const char *name;
        tripoint front_off;
        tripoint right_off;
    };
    const impale_dir cases[] = {
        { "south", tripoint::south, tripoint( 1, 2, 0 ) },
        { "southeast", tripoint::south_east, tripoint( 2, 1, 0 ) }
    };

    for( const impale_dir &dir : cases ) {
        SECTION( dir.name ) {
            setup_impale_attacker( player );
            const tripoint_bub_ms player_pos = player.pos_bub();
            monster &front = spawn_test_monster( "mon_zombie", player_pos + dir.front_off );
            monster &right = spawn_test_monster( "mon_zombie", player_pos + dir.right_off );
            REQUIRE( front.pos_bub() == player_pos + dir.front_off );
            REQUIRE( right.pos_bub() == player_pos + dir.right_off );

            REQUIRE( force_impale_until_primary_hits( player, front ) );
            CHECK( front.has_effect( effect_hit_by_player ) );
            CHECK( right.has_effect( effect_hit_by_player ) );
        }
    }
}
