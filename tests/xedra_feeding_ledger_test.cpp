#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "coordinates.h"
#include "dialogue.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "event.h"
#include "event_bus.h"
#include "global_vars.h"
#include "map_helpers.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "morale_types.h"
#include "npc.h"
#include "player_helpers.h"
#include "point.h"
#include "talker.h"
#include "type_id.h"

// Xedra Evolved vampire feeding (data/mods/Xedra_Evolved/lua/feeding_ledger.lua and the
// feeding EoCs in mutations/vampire_trait_eocs.json).  These tests run when Xedra Evolved is
// loaded (--mods=xedra_evolved) and return early otherwise.  The bagged-blood rules are JSON
// and are tested with or without Lua; the ledger needs Lua.

static const effect_on_condition_id
EOC_VAMPIRE_DRINK_BLOOD_WITH_FANGS_activated( "EOC_VAMPIRE_DRINK_BLOOD_WITH_FANGS_activated" );
static const effect_on_condition_id
EOC_VAMPIRE_DRINK_FROM_HUMAN_IN_COMBAT( "EOC_VAMPIRE_DRINK_FROM_HUMAN_IN_COMBAT" );
static const effect_on_condition_id
EOC_XE_FEEDING_LEDGER_RECORD_LIVE( "EOC_XE_FEEDING_LEDGER_RECORD_LIVE" );

static const efftype_id effect_drank_blood_recently( "effect_drank_blood_recently" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_vampire_blood_drinking( "effect_vampire_blood_drinking" );

static const itype_id itype_blood( "blood" );
static const itype_id itype_demihuman_blood( "demihuman_blood" );
static const itype_id itype_fae_blood( "fae_blood" );
static const itype_id itype_mutant_human_blood( "mutant_human_blood" );

static const mod_id mod_xedra_evolved( "xedra_evolved" );

static const morale_type morale_drank_blood( "morale_drank_blood" );
static const morale_type morale_xe_varied_palate( "morale_xe_varied_palate" );

static const trait_id trait_BLOOD_FUN( "BLOOD_FUN" );
static const trait_id trait_VAMPIRE( "VAMPIRE" );

static const vitamin_id vitamin_human_blood_vitamin( "human_blood_vitamin" );

namespace
{

const std::string palate_message = "You savor the variety of your recent meals.";

bool xedra_loaded()
{
    return EOC_XE_FEEDING_LEDGER_RECORD_LIVE.is_valid();
}

bool ledger_active()
{
    return xedra_loaded() && cata_lua::is_enabled() &&
           cata_lua::has_handler( "xe.feeding_ledger.record_live" );
}

void make_vampire( Character &who )
{
    who.set_mutation( trait_VAMPIRE );
    who.set_mutation( trait_BLOOD_FUN );
    REQUIRE( who.has_trait( trait_VAMPIRE ) );
    who.vitamin_set( vitamin_human_blood_vitamin, 0 );
}

void feed_bagged( Character &who, const itype_id &blood )
{
    who.clear_morale();
    who.remove_effect( effect_drank_blood_recently );
    get_event_bus().send<event_type::character_eats_item>( who.getID(), blood );
}

// The tail of a fang feed: EOC_VAMPIRE_DRINK_BLOOD_WITH_FANGS_activated names the kind and
// queues this EoC on the feeder.
void feed_live( Character &who, const std::string &kind )
{
    who.clear_morale();
    who.remove_effect( effect_drank_blood_recently );
    who.set_value( "xe_feed_kind", diag_value{ kind } );
    who.add_effect( effect_vampire_blood_drinking, 4_turns );
    dialogue d( get_talker_for( who ), nullptr );
    REQUIRE( EOC_VAMPIRE_DRINK_FROM_HUMAN_IN_COMBAT->activate( d ) );
    who.remove_effect( effect_vampire_blood_drinking );
}

int window_turns( const Character &who )
{
    return to_turns<int>( who.get_effect_dur( effect_drank_blood_recently ) );
}

// The base window is 600 + rand(600) turns; the ledger adds `minutes` on top.
void check_window( const Character &who, int minutes )
{
    CAPTURE( minutes );
    CHECK( window_turns( who ) >= 600 + 60 * minutes );
    CHECK( window_turns( who ) <= 1200 + 60 * minutes );
}

int ledger_entries( const Character &who )
{
    const diag_value *val = who.maybe_get_value( "xe_feeding_ledger" );
    if( val == nullptr || val->str().empty() ) {
        return 0;
    }
    int entries = 1;
    for( const char c : val->str() ) {
        if( c == ';' ) {
            ++entries;
        }
    }
    return entries;
}

int count_messages( const std::string &text )
{
    int found = 0;
    for( const std::pair<std::string, std::string> &msg : Messages::recent_messages( 50 ) ) {
        if( msg.second == text ) {
            ++found;
        }
    }
    return found;
}

void reset_feeding()
{
    clear_map();
    clear_avatar();
    Messages::clear_messages();
    // The script sets this on game_load and game_start, which tests do not send.  Without Lua
    // it stays 0, so a live feed does not call run_lua.
    get_globals().set_global_value( "xe_feeding_ledger_lua", ledger_active() ? 1 : 0 );
    calendar::turn += 1_hours;
}

} // namespace

TEST_CASE( "xedra_bagged_blood_gives_less_and_its_morale_steps_down", "[lua][xedra_evolved]" )
{
    if( !xedra_loaded() ) {
        return;
    }
    restore_on_out_of_scope restore_turn( calendar::turn );
    on_out_of_scope cleanup( []() {
        get_globals().remove_global_value( "xe_feeding_ledger_lua" );
        clear_avatar();
    } );
    reset_feeding();
    avatar &you = get_avatar();
    make_vampire( you );

    // Bagged blood gives 75% of the 400-500 a live feed gives, however often it is drunk.
    for( int i = 0; i < 4; ++i ) {
        CAPTURE( i );
        const int before = you.vitamin_get( vitamin_human_blood_vitamin );
        feed_bagged( you, itype_blood );
        const int gained = you.vitamin_get( vitamin_human_blood_vitamin ) - before;
        CHECK( gained >= 300 );
        CHECK( gained <= 375 );
    }
    const int before_live = you.vitamin_get( vitamin_human_blood_vitamin );
    feed_live( you, "human" );
    const int gained_live = you.vitamin_get( vitamin_human_blood_vitamin ) - before_live;
    CHECK( gained_live >= 400 );
    CHECK( gained_live <= 500 );

    // Blood Fun's +30 halves with each bagged feed in a row, to nothing from the third on,
    // and a live feed restores it.
    const std::vector<std::pair<bool, int>> morale_steps = {
        { false, 15 }, { false, 7 }, { false, 0 }, { false, 0 }, { true, 30 }, { false, 15 }
    };
    for( const std::pair<bool, int> &step : morale_steps ) {
        CAPTURE( step.first, step.second );
        if( step.first ) {
            feed_live( you, "human" );
        } else {
            feed_bagged( you, itype_blood );
        }
        CHECK( you.has_morale( morale_drank_blood ) == step.second );
    }
}

TEST_CASE( "xedra_feeding_variety_gives_morale_and_a_longer_window", "[lua][xedra_evolved]" )
{
    if( !ledger_active() ) {
        return;
    }
    restore_on_out_of_scope restore_turn( calendar::turn );
    on_out_of_scope cleanup( []() {
        get_globals().remove_global_value( "xe_feeding_ledger_lua" );
        clear_avatar();
    } );
    reset_feeding();
    avatar &you = get_avatar();
    make_vampire( you );

    // One kind: no variety morale and no longer window.
    feed_bagged( you, itype_blood );
    CHECK( ledger_entries( you ) == 1 );
    CHECK( you.has_morale( morale_xe_varied_palate ) == 0 );
    check_window( you, 0 );

    // The same kind again adds nothing.
    feed_bagged( you, itype_blood );
    CHECK( you.has_morale( morale_xe_varied_palate ) == 0 );
    check_window( you, 0 );
    CHECK( count_messages( palate_message ) == 0 );

    // A second kind: +5 and 10 more minutes, with a message the first time only.
    feed_bagged( you, itype_demihuman_blood );
    CHECK( you.has_morale( morale_xe_varied_palate ) == 5 );
    check_window( you, 10 );
    CHECK( count_messages( palate_message ) == 1 );

    // A live feed on a third kind: +10, and 10 minutes for the live feed on top.
    feed_live( you, "fae" );
    CHECK( you.has_morale( morale_xe_varied_palate ) == 10 );
    check_window( you, 30 );

    // Four kinds: +15 and the 40-minute cap.
    feed_live( you, "feral" );
    CHECK( you.has_morale( morale_xe_varied_palate ) == 15 );
    check_window( you, 40 );

    // Five kinds: still +15 and still capped at 40 minutes.
    feed_live( you, "renfield" );
    CHECK( you.has_morale( morale_xe_varied_palate ) == 15 );
    check_window( you, 40 );
    CHECK( count_messages( palate_message ) == 1 );
    CHECK( ledger_entries( you ) == 6 );

    // Feeds older than three days drop out of the ledger.
    calendar::turn += 3_days + 1_hours;
    feed_bagged( you, itype_mutant_human_blood );
    CHECK( ledger_entries( you ) == 1 );
    CHECK( you.has_morale( morale_xe_varied_palate ) == 0 );
    check_window( you, 0 );

    // The ledger keeps at most 20 feeds.
    for( int i = 0; i < 25; ++i ) {
        calendar::turn += 1_minutes;
        feed_bagged( you, itype_fae_blood );
    }
    CHECK( ledger_entries( you ) == 20 );

    // An unknown or missing kind is not recorded, and the kind is used up by the feed.
    const int entries = ledger_entries( you );
    feed_live( you, "goblin" );
    CHECK( ledger_entries( you ) == entries );
    CHECK( you.maybe_get_value( "xe_feed_kind" ) == nullptr );
}

TEST_CASE( "xedra_feeding_ledger_covers_npc_vampires", "[lua][xedra_evolved]" )
{
    if( !ledger_active() ) {
        return;
    }
    restore_on_out_of_scope restore_turn( calendar::turn );
    on_out_of_scope cleanup( []() {
        get_globals().remove_global_value( "xe_feeding_ledger_lua" );
        clear_avatar();
        clear_npcs();
    } );
    reset_feeding();
    npc &vampire = spawn_npc( get_avatar().pos_bub().xy() + point::south * 6, "test_talker" );
    make_vampire( vampire );

    feed_bagged( vampire, itype_blood );
    feed_bagged( vampire, itype_fae_blood );
    CHECK( ledger_entries( vampire ) == 2 );
    CHECK( vampire.has_morale( morale_xe_varied_palate ) == 5 );
    check_window( vampire, 10 );
    // The avatar's own ledger is untouched.
    CHECK( ledger_entries( get_avatar() ) == 0 );

    feed_live( vampire, "human" );
    CHECK( ledger_entries( vampire ) == 3 );
    check_window( vampire, 20 );
}

TEST_CASE( "xedra_fang_feeding_names_the_kind_of_blood", "[lua][xedra_evolved]" )
{
    if( !xedra_loaded() ) {
        return;
    }
    reset_feeding();
    avatar &you = get_avatar();
    restore_on_out_of_scope restore_turn( calendar::turn );
    on_out_of_scope cleanup( [&you]() {
        get_globals().remove_global_value( "xe_feeding_ledger_lua" );
        you.queued_effect_on_conditions = queued_eocs();
        you.remove_effect( effect_vampire_blood_drinking );
        clear_avatar();
        clear_npcs();
        clear_map();
    } );
    make_vampire( you );

    const std::vector<std::pair<std::string, std::string>> victims = {
        { "mon_feral_human_pipe", "feral" },
        { "mon_renfield", "renfield" },
        { "mon_changeling", "fae" },
    };
    int offset = 2;
    for( const std::pair<std::string, std::string> &victim : victims ) {
        CAPTURE( victim.first );
        you.remove_value( "xe_feed_kind" );
        monster &mon = spawn_test_monster( victim.first, you.pos_bub() + tripoint::east * offset );
        offset += 2;
        mon.add_effect( effect_stunned, 1_minutes );
        dialogue d( get_talker_for( mon ), get_talker_for( you ) );
        EOC_VAMPIRE_DRINK_BLOOD_WITH_FANGS_activated->activate( d );
        const diag_value *kind = you.maybe_get_value( "xe_feed_kind" );
        REQUIRE( kind != nullptr );
        CHECK( kind->str() == victim.second );
    }

    you.remove_value( "xe_feed_kind" );
    npc &donor = spawn_npc( you.pos_bub().xy() + point::south * 4, "test_talker" );
    donor.add_effect( effect_stunned, 1_minutes );
    dialogue d( get_talker_for( donor ), get_talker_for( you ) );
    EOC_VAMPIRE_DRINK_BLOOD_WITH_FANGS_activated->activate( d );
    const diag_value *kind = you.maybe_get_value( "xe_feed_kind" );
    REQUIRE( kind != nullptr );
    CHECK( kind->str() == "human" );
}

TEST_CASE( "xedra_feeding_ledger_waits_for_lua", "[lua][xedra_evolved]" )
{
    if( !xedra_loaded() ) {
        return;
    }
    CHECK( mod_xedra_evolved->lua_optional );
    restore_on_out_of_scope restore_turn( calendar::turn );
    on_out_of_scope cleanup( []() {
        get_globals().remove_global_value( "xe_feeding_ledger_lua" );
        clear_avatar();
    } );
    reset_feeding();
    // Until the script's game_load or game_start handler sets it, the live-feed EoC does not
    // call into Lua, which is what a build without Lua relies on.
    get_globals().set_global_value( "xe_feeding_ledger_lua", 0 );
    avatar &you = get_avatar();
    make_vampire( you );
    feed_live( you, "human" );
    CHECK( ledger_entries( you ) == 0 );

    if( !cata_lua::is_enabled() ) {
        CHECK_FALSE( cata_lua::has_handler( "xe.feeding_ledger.record_live" ) );
        return;
    }
    // The script's load handlers set the global.
    get_event_bus().send<event_type::game_load>( std::string( "test" ) );
    CHECK( get_globals().get_global_value( "xe_feeding_ledger_lua" ).dbl() == 1 );
}
