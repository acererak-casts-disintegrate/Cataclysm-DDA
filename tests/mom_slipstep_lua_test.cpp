#include <string>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "coordinates.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "field_type.h"
#include "game.h"
#include "item.h"
#include "line.h"
#include "magic.h"
#include "map.h"
#include "map_helpers.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "monster.h"
#include "npc.h"
#include "player_helpers.h"
#include "point.h"
#include "talker.h"
#include "type_id.h"
#include "units.h"

static const effect_on_condition_id
EOC_TELEPORT_SLIPSTEP_INITIATE( "EOC_TELEPORT_SLIPSTEP_INITIATE" );

static const efftype_id effect_invisibility( "invisibility" );
static const efftype_id effect_tindrift( "tindrift" );

static const field_type_str_id field_fd_clairvoyant( "fd_clairvoyant" );
static const field_type_str_id field_fd_fire( "fd_fire" );

static const furn_str_id furn_f_displaycase( "f_displaycase" );

static const itype_id itype_log( "log" );
static const itype_id itype_rock( "rock" );

static const spell_id spell_teleport_slipstep( "teleport_slipstep" );

static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_lava( "t_lava" );
static const ter_str_id ter_t_pit_spiked( "t_pit_spiked" );
static const ter_str_id ter_t_wall( "t_wall" );

static const trait_id trait_DEBUG_CLAIRVOYANCE_PLUS( "DEBUG_CLAIRVOYANCE_PLUS" );
static const trait_id trait_TELEPORTER( "TELEPORTER" );

// The reality bubble can shift when the avatar moves, so checks after a move compare absolute
// positions.
namespace
{

bool slipstep_active()
{
    return cata_lua::is_enabled() && cata_lua::has_handler( "mom.slipstep.cast" );
}

// A caster with Intelligence 10 (scaling 1) at noon on a clear map.
avatar &slipstep_caster()
{
    clear_map();
    clear_avatar();
    set_time_to_day();
    return get_avatar();
}

void refresh_vision( Character &who )
{
    map &here = get_map();
    here.invalidate_map_cache( who.posz() );
    here.build_map_cache( who.posz(), true );
    who.recalc_sight_limits();
    if( who.is_avatar() ) {
        here.invalidate_visibility_cache();
        here.update_visibility_cache( who.posz() );
    }
}

// Runs the scorer for `who` with `range`; returns its result: moved, no_threat or nowhere_better.
std::string slip( Character &who, int range )
{
    refresh_vision( who );
    dialogue d( get_talker_for( who ), nullptr );
    std::string err;
    const bool ran = cata_lua::run_handler( "mom.slipstep.cast", d,
    { { "range", diag_value( range ) } }, &err );
    INFO( err );
    REQUIRE( ran );
    return d.get_value( "slipstep_result" ).str();
}

double cost_factor( Character &who )
{
    refresh_vision( who );
    dialogue d( get_talker_for( who ), nullptr );
    std::string err;
    const double factor = cata_lua::eval_math( "mom.slipstep.cost_factor", d, {}, &err );
    INFO( err );
    CHECK( err.empty() );
    return factor;
}

void wall_column( int x, const tripoint_bub_ms &origin )
{
    map &here = get_map();
    for( int y = -14; y <= 14; ++y ) {
        here.ter_set( origin + tripoint( x, y, 0 ), ter_t_wall );
    }
}

} // namespace

TEST_CASE( "mom_slipstep_moves_away_from_threats", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_npcs();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_abs_ms abs_start = you.pos_abs();
    monster &zombie = spawn_test_monster( "mon_zombie", start + tripoint::east * 2 );

    SECTION( "to a tile further from the threat, within range" ) {
        CHECK( slip( you, 6 ) == "moved" );
        CHECK( you.pos_abs() != abs_start );
        CHECK( rl_dist( you.pos_abs(), abs_start ) <= 6 );
        CHECK( rl_dist( you.pos_abs(), zombie.pos_abs() ) >= 7 );
    }

    SECTION( "never into a dangerous field" ) {
        map &here = get_map();
        // Fire on every tile more than 2 west of the caster, the safest side.
        for( int x = -12; x <= -3; ++x ) {
            for( int y = -12; y <= 12; ++y ) {
                here.add_field( start + tripoint( x, y, 0 ), field_fd_fire, 1 );
            }
        }
        CHECK( slip( you, 6 ) == "moved" );
        CHECK_FALSE( here.get_field( you.pos_bub(), field_fd_fire ) );
        CHECK( you.pos_abs().x() >= abs_start.x() - 2 );
    }

    SECTION( "never into lava or a pit" ) {
        map &here = get_map();
        const ter_str_id hazard = GENERATE( ter_t_lava, ter_t_pit_spiked );
        CAPTURE( hazard.str() );
        for( int x = -12; x <= -3; ++x ) {
            for( int y = -12; y <= 12; ++y ) {
                here.ter_set( start + tripoint( x, y, 0 ), hazard );
            }
        }
        CHECK( slip( you, 6 ) == "moved" );
        CHECK( here.ter( you.pos_bub() ) != hazard );
        CHECK( you.pos_abs().x() >= abs_start.x() - 2 );
    }

    SECTION( "an invisible creature is not a threat, and the cost does not give it away" ) {
        zombie.add_effect( effect_invisibility, 1_hours );
        CHECK( cost_factor( you ) == Approx( 0.25 ) );
        CHECK( slip( you, 6 ) == "no_threat" );
        CHECK( you.pos_abs() == abs_start );
    }

    SECTION( "a hallucination counts as a threat" ) {
        zombie.hallucination = true;
        CHECK( slip( you, 6 ) == "moved" );
        CHECK( rl_dist( you.pos_abs(), zombie.pos_abs() ) >= 7 );
    }

    SECTION( "with nothing hostile in sight it stays put and costs a quarter" ) {
        CHECK( cost_factor( you ) == Approx( 1.0 ) );
        g->remove_zombie( zombie );
        CHECK( cost_factor( you ) == Approx( 0.25 ) );
        CHECK( slip( you, 6 ) == "no_threat" );
        CHECK( you.pos_abs() == abs_start );
    }
}

TEST_CASE( "mom_slipstep_lands_only_where_the_caster_can_see", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_abs_ms abs_start = you.pos_abs();
    spawn_test_monster( "mon_zombie", start + tripoint::east * 2 );
    // A wall 2 west of the caster: the tiles behind it are out of the zombie's sight.
    wall_column( -2, start );

    SECTION( "a wall blocks tiles behind it" ) {
        CHECK( slip( you, 8 ) == "moved" );
        CHECK( you.pos_abs().x() > abs_start.x() - 2 );
    }

    SECTION( "clairvoyance opens them" ) {
        you.toggle_trait( trait_DEBUG_CLAIRVOYANCE_PLUS );
        CHECK( slip( you, 8 ) == "moved" );
        CHECK( you.pos_abs().x() < abs_start.x() - 2 );
    }

    SECTION( "so do clairvoyance fields, which Mind Over Matter's Clairvoyance makes" ) {
        map &here = get_map();
        for( int x = -8; x <= -3; ++x ) {
            for( int y = -8; y <= 8; ++y ) {
                here.add_field( start + tripoint( x, y, 0 ), field_fd_clairvoyant, 1 );
            }
        }
        CHECK( slip( you, 8 ) == "moved" );
        CHECK( you.pos_abs().x() < abs_start.x() - 2 );
    }
}

TEST_CASE( "mom_slipstep_stays_when_nowhere_is_better", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_abs_ms abs_start = you.pos_abs();
    map &here = get_map();
    // A two-tile cell holding the caster and, to the east, the zombie.
    for( int x = -1; x <= 2; ++x ) {
        for( int y = -1; y <= 1; ++y ) {
            if( y != 0 || x == -1 || x == 2 ) {
                here.ter_set( start + tripoint( x, y, 0 ), ter_t_wall );
            }
        }
    }
    spawn_test_monster( "mon_zombie", start + tripoint::east );
    CHECK( slip( you, 6 ) == "nowhere_better" );
    CHECK( you.pos_abs() == abs_start );
}

TEST_CASE( "mom_slipstep_prefers_hiding_to_cover", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_abs_ms abs_start = you.pos_abs();
    map &here = get_map();
    // Walls all around, but for a corridor east to the zombie, a niche to the south out of its
    // sight, and a tile to the west in its sight behind a display case.  Every tile in range is
    // 12 or more from the zombie, so distance scores them the same.
    for( int x = -4; x <= 4; ++x ) {
        for( int y = -4; y <= 4; ++y ) {
            here.ter_set( start + tripoint( x, y, 0 ), ter_t_wall );
        }
    }
    const tripoint_bub_ms behind_case = start + tripoint::west * 2;
    for( int x = -2; x <= 4; ++x ) {
        here.ter_set( start + tripoint( x, 0, 0 ), ter_t_floor );
    }
    here.ter_set( start + tripoint::south, ter_t_floor );
    here.ter_set( start + tripoint::south * 2, ter_t_floor );
    here.furn_set( start + tripoint::west, furn_f_displaycase );
    monster &zombie = spawn_test_monster( "mon_zombie", start + tripoint::east * 16 );
    refresh_vision( you );
    REQUIRE( here.obstacle_coverage( zombie.pos_bub(), behind_case ) == 80 );
    REQUIRE( zombie.sees( here, behind_case ) );
    REQUIRE_FALSE( zombie.sees( here, start + tripoint::south * 2 ) );

    CHECK( slip( you, 3 ) == "moved" );
    CHECK( you.pos_abs().x() == abs_start.x() );
    CHECK( you.pos_abs().y() > abs_start.y() );
}

TEST_CASE( "mom_slipstep_leaves_a_burning_tile_for_a_worse_one", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_abs_ms abs_start = you.pos_abs();
    map &here = get_map();
    // A dead-end corridor with the zombie at its open end: every other tile is nearer to it.
    for( int x = -1; x <= 4; ++x ) {
        for( int y = -1; y <= 1; ++y ) {
            if( y != 0 || x == -1 || x == 4 ) {
                here.ter_set( start + tripoint( x, y, 0 ), ter_t_wall );
            }
        }
    }
    spawn_test_monster( "mon_zombie", start + tripoint::east * 3 );

    SECTION( "unharmed, the caster stays" ) {
        CHECK( slip( you, 6 ) == "nowhere_better" );
        CHECK( you.pos_abs() == abs_start );
    }
    SECTION( "in fire, the caster moves" ) {
        here.add_field( start, field_fd_fire, 1 );
        CHECK( slip( you, 6 ) == "moved" );
        CHECK( you.pos_abs() == abs_start + tripoint::east );
    }
}

TEST_CASE( "mom_slipstep_works_for_npc_casters", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_npcs();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    npc &caster = spawn_npc( ( you.pos_bub() + tripoint::north * 10 ).xy(), "test_talker" );
    const tripoint_bub_ms start = caster.pos_bub();
    const tripoint_abs_ms abs_start = caster.pos_abs();
    monster &zombie = spawn_test_monster( "mon_zombie", start + tripoint::east * 2 );
    REQUIRE( zombie.attitude_to( caster ) == Creature::Attitude::HOSTILE );

    SECTION( "through the power's EoC, with no Nether Attunement scaling set beforehand" ) {
        caster.magic->learn_spell( spell_teleport_slipstep, caster, true );
        caster.magic->get_spell( spell_teleport_slipstep ).set_level( caster, 5 );
        // Its class's gear is over the carried-volume limit, so swap it for a rock.
        caster.clear_worn();
        item rock( itype_rock );
        caster.wield( rock );
        REQUIRE_FALSE( caster.maybe_get_value( "nether_attunement_power_scaling" ) );
        refresh_vision( caster );
        dialogue d( get_talker_for( caster ), nullptr );
        CHECK( EOC_TELEPORT_SLIPSTEP_INITIATE->activate( d ) );
        CHECK( caster.pos_abs() != abs_start );
        CHECK( rl_dist( caster.pos_abs(), zombie.pos_abs() ) > 2 );
    }

    SECTION( "but not from the player's hallucinations" ) {
        zombie.hallucination = true;
        CHECK( slip( caster, 6 ) == "no_threat" );
        CHECK( caster.pos_abs() == abs_start );
    }
}

TEST_CASE( "mom_slipstep_power_end_to_end", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    you.magic->learn_spell( spell_teleport_slipstep, you, true );
    spell &power = you.magic->get_spell( spell_teleport_slipstep );
    power.set_level( you, 5 );
    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_abs_ms abs_start = you.pos_abs();
    monster &zombie = spawn_test_monster( "mon_zombie", start + tripoint::east * 2 );
    refresh_vision( you );

    SECTION( "the cost is 3000 less 75 a level, a quarter with no threat" ) {
        CHECK( power.energy_cost( you ) == 2625 );
        g->remove_zombie( zombie );
        refresh_vision( you );
        CHECK( power.energy_cost( you ) == 656 );
    }

    SECTION( "the power's EoC moves the caster within its range" ) {
        dialogue d( get_talker_for( you ), nullptr );
        CHECK( EOC_TELEPORT_SLIPSTEP_INITIATE->activate( d ) );
        CHECK( you.pos_abs() != abs_start );
        // Level 5 at Intelligence 10: 3 + 0.4 x 5 = 5 tiles, less with little Nether Attunement.
        CHECK( rl_dist( you.pos_abs(), abs_start ) <= 5 );
        CHECK( rl_dist( you.pos_abs(), zombie.pos_abs() ) > 2 );
    }

    SECTION( "too much gear and it fails" ) {
        // Level 5 at Intelligence 10 carries 5 + 3.5 x 5 = 22.5 L, less with little Nether Attunement.
        item log( itype_log );
        REQUIRE( log.volume() > 22500_ml );
        you.wield( log );
        dialogue d( get_talker_for( you ), nullptr );
        EOC_TELEPORT_SLIPSTEP_INITIATE->activate( d );
        CHECK( you.pos_abs() == abs_start );
    }
}

TEST_CASE( "mom_slipstep_lets_hounds_follow_only_when_it_moves_you", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    you.set_mutation( trait_TELEPORTER );
    const tripoint_bub_ms start = you.pos_bub();
    // Out of threat range, but within the 50 tiles at which a hound can follow a teleport.
    spawn_test_monster( "mon_hound_tindalos", start + tripoint::south * 30 );

    SECTION( "no move, no trail" ) {
        CHECK( slip( you, 6 ) == "no_threat" );
        CHECK_FALSE( you.has_effect( effect_tindrift ) );
    }
    SECTION( "a move leaves one" ) {
        spawn_test_monster( "mon_zombie", start + tripoint::east * 2 );
        CHECK( slip( you, 6 ) == "moved" );
        CHECK( you.has_effect( effect_tindrift ) );
    }
}

TEST_CASE( "mom_slipstep_worst_case_fits_the_limits", "[lua][mindovermatter]" )
{
    if( !slipstep_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    avatar &you = slipstep_caster();
    const tripoint_bub_ms start = you.pos_bub();
    restore_on_out_of_scope restore_trigdist( trigdist );
    trigdist = GENERATE( true, false );
    CAPTURE( trigdist );
    // Twelve zombies near the edge of the threat radius, under either distance rule.  Six of them
    // count, each far from every tile: about the most line-of-sight work the scorer can do.
    for( int i = 0; i < 12; ++i ) {
        spawn_test_monster( "mon_zombie", start + tripoint( i % 6 - 3, i < 6 ? -19 : 19, 0 ) );
    }
    const std::string result = slip( you, 12 );
    CHECK( ( result == "moved" || result == "nowhere_better" ) );
}
