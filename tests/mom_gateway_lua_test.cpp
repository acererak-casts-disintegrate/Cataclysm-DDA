#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "coordinates.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "item.h"
#include "line.h"
#include "magic.h"
#include "map.h"
#include "map_helpers.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "monster.h"
#include "player_helpers.h"
#include "point.h"
#include "talker.h"
#include "type_id.h"

static const effect_on_condition_id
EOC_TELEPORT_GATEWAY_ATTUNE_SUCCESS( "EOC_TELEPORT_GATEWAY_ATTUNE_SUCCESS" );
static const effect_on_condition_id
EOC_TELEPORT_GATEWAY_SELECTOR( "EOC_TELEPORT_GATEWAY_SELECTOR" );
static const effect_on_condition_id
EOC_TELEPORT_RELOCATION_PRE_CHECK( "EOC_TELEPORT_RELOCATION_PRE_CHECK" );

static const itype_id itype_rock( "rock" );

static const activity_id ACT_PSI_TELEPORTER_ATTUNING( "ACT_PSI_TELEPORTER_ATTUNING" );

static const efftype_id effect_teleporter_attuning_to_area( "effect_teleporter_attuning_to_area" );

static const spell_id spell_teleport_gateway( "teleport_gateway" );
static const spell_id spell_teleport_relocation( "teleport_relocation" );

static const trait_id trait_FORGETFUL( "FORGETFUL" );
static const trait_id trait_GOODMEMORY( "GOODMEMORY" );

namespace
{

bool gateway_active()
{
    return cata_lua::is_enabled() && cata_lua::has_handler( "mom.gateway.open" );
}

// A caster with Intelligence 20 (Gateway's maximum level is 1.5 x Intelligence) at `level`.
avatar &gateway_caster( int level )
{
    clear_map();
    clear_avatar();
    avatar &you = get_avatar();
    you.int_max = 20;
    you.reset_stats();
    you.magic->learn_spell( spell_teleport_gateway, you, true );
    you.magic->get_spell( spell_teleport_gateway ).set_level( you, level );
    REQUIRE( you.magic->get_spell( spell_teleport_gateway ).get_level() == level );
    return you;
}

void store_destination( Character &who, int slot, const tripoint_abs_ms &pos,
                        const std::string &name )
{
    who.set_value( "gateway_destination_" + std::to_string( slot ), diag_value{ pos } );
    who.set_value( "gateway_destination_name_" + std::to_string( slot ), diag_value{ name } );
}

cata_lua::menu_for_test open_gateway( Character &who, const std::vector<int> &answers )
{
    cata_lua::set_menu_answers_for_test( answers );
    dialogue d( get_talker_for( who ), nullptr );
    std::string err;
    REQUIRE( cata_lua::run_handler( "mom.gateway.open", d, {}, &err ) );
    return cata_lua::last_menu_for_test();
}

// The queued attunement successes, oldest first.
std::vector<queued_eoc> queued_successes( const Character &who )
{
    std::vector<queued_eoc> found;
    for( const queued_eoc &q : who.queued_effect_on_conditions.list ) {
        if( q.eoc == EOC_TELEPORT_GATEWAY_ATTUNE_SUCCESS ) {
            found.push_back( q );
        }
    }
    return found;
}

int count_messages( const std::string &text )
{
    int found = 0;
    for( const std::pair<std::string, std::string> &msg : Messages::recent_messages( 20 ) ) {
        if( msg.second == text ) {
            ++found;
        }
    }
    return found;
}

} // namespace

TEST_CASE( "mom_gateway_slots_follow_spell_level_and_memory", "[lua][mindovermatter]" )
{
    if( !gateway_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::clear_menu_answers_for_test();
        clear_avatar();
    } );

    struct slot_case {
        int level;
        bool good_memory;
        bool forgetful;
        size_t slots;
    };
    // One slot at level 0, then one per 2 levels; Good Memory x1.2, Forgetful /1.33.
    const std::vector<slot_case> cases = {
        { 0, false, false, 1 },
        { 1, false, false, 1 },
        { 2, false, false, 2 },
        { 9, false, false, 5 },
        { 30, false, false, 16 },
        { 5, true, false, 4 },
        { 4, false, true, 2 },
        { 10, true, true, 5 },
    };
    for( const slot_case &c : cases ) {
        CAPTURE( c.level, c.good_memory, c.forgetful );
        avatar &you = gateway_caster( c.level );
        if( c.good_memory ) {
            you.set_mutation( trait_GOODMEMORY );
        }
        if( c.forgetful ) {
            you.set_mutation( trait_FORGETFUL );
        }
        const cata_lua::menu_for_test menu = open_gateway( you, { 0 } );
        CHECK( menu.entries.size() == c.slots );
        for( const cata_lua::menu_for_test::entry &entry : menu.entries ) {
            CHECK( entry.text == "Gateway: not attuned" );
            CHECK( entry.disabled.empty() );
        }
    }

    // Keys 1 to 9, then 0, then assigned by the menu.
    avatar &you = gateway_caster( 30 );
    const cata_lua::menu_for_test menu = open_gateway( you, { 0 } );
    REQUIRE( menu.entries.size() == 16 );
    CHECK( menu.entries[0].key == '1' );
    CHECK( menu.entries[8].key == '9' );
    CHECK( menu.entries[9].key == '0' );
    CHECK( menu.entries[10].key == -1 );
}

TEST_CASE( "mom_gateway_attunes_and_travels", "[lua][mindovermatter]" )
{
    if( !gateway_active() ) {
        return;
    }
    // Attuning queues EoCs on the avatar, which clear_avatar() leaves alone.
    restore_on_out_of_scope restore_queue( get_avatar().queued_effect_on_conditions );
    get_avatar().queued_effect_on_conditions = queued_eocs();
    on_out_of_scope cleanup( []() {
        cata_lua::clear_menu_answers_for_test();
        clear_avatar();
        clear_map();
    } );
    avatar &you = gateway_caster( 2 );
    map &here = get_map();
    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_abs_ms cabin = here.get_abs( start + tripoint::east * 5 );

    SECTION( "attuning starts the activity and queues the slot's success" ) {
        // Slot 2 holds nothing, so its menu offers only "Attune to Area".
        const cata_lua::menu_for_test menu = open_gateway( you, { 2, 1 } );
        REQUIRE( menu.entries.size() == 1 );
        CHECK( menu.entries[0].text == "Attune to Area" );
        CHECK( you.has_effect( effect_teleporter_attuning_to_area ) );
        CHECK( you.activity.id() == ACT_PSI_TELEPORTER_ATTUNING );
        const std::vector<queued_eoc> queued = queued_successes( you );
        REQUIRE( queued.size() == 1 );
        // Level 2: 8 hours less 2 x 20 minutes.
        CHECK( queued[0].time == calendar::turn + 28800_seconds - 2400_seconds );
        CHECK( queued[0].context.at( "gateway_slot" ).dbl() == 2 );
        CHECK( queued[0].context.at( "gateway_default_name" ).str() == "Destination 2" );
    }

    SECTION( "attunement takes at least 30 minutes" ) {
        you.magic->get_spell( spell_teleport_gateway ).set_level( you, 25 );
        open_gateway( you, { 1, 1 } );
        const std::vector<queued_eoc> queued = queued_successes( you );
        REQUIRE( queued.size() == 1 );
        CHECK( queued[0].time == calendar::turn + 1800_seconds );
    }

    SECTION( "a cancelled attunement cannot finish a later one" ) {
        open_gateway( you, { 1, 1 } );
        you.remove_effect( effect_teleporter_attuning_to_area );
        open_gateway( you, { 2, 1 } );
        const std::vector<queued_eoc> queued = queued_successes( you );
        REQUIRE( queued.size() == 2 );
        for( const queued_eoc &q : queued ) {
            CAPTURE( q.context.at( "gateway_slot" ).dbl() );
            dialogue d( get_talker_for( you ), nullptr, {}, q.context );
            CHECK( EOC_TELEPORT_GATEWAY_ATTUNE_SUCCESS->test_condition( d ) ==
                   ( q.context.at( "gateway_slot" ).dbl() == 2 ) );
        }
    }

    SECTION( "an unnamed destination is named after its slot" ) {
        dialogue d( get_talker_for( you ), nullptr );
        std::string err;
        REQUIRE( cata_lua::run_handler( "mom.gateway.attuned", d, {
            { "slot", diag_value{ 2.0 } }, { "name", diag_value{ std::string() } }
        }, &err ) );
        CHECK( you.get_value( "gateway_destination_name_2" ).str() == "Destination 2" );
        REQUIRE( cata_lua::run_handler( "mom.gateway.attuned", d, {
            { "slot", diag_value{ 1.0 } }, { "name", diag_value{ std::string( "Home" ) } }
        }, &err ) );
        // A lower slot leaves the highest where it was.
        CHECK( you.get_value( "gateway_highest_slot" ).dbl() == 2 );
    }

    SECTION( "a named slot takes the caster there" ) {
        you.setpos( here, here.get_bub( cabin ) );
        dialogue d( get_talker_for( you ), nullptr );
        std::string err;
        REQUIRE( cata_lua::run_handler( "mom.gateway.attuned", d, {
            { "slot", diag_value{ 2.0 } }, { "name", diag_value{ std::string( "Cabin" ) } }
        }, &err ) );
        CHECK( you.get_value( "gateway_destination_2" ).tripoint() == cabin );
        CHECK( you.get_value( "gateway_destination_name_2" ).str() == "Cabin" );
        CHECK( you.get_value( "gateway_highest_slot" ).dbl() == 2 );

        you.setpos( here, start );
        you.set_value( "teleport_total_carried_volume", diag_value{ 1.0 } );
        const cata_lua::menu_for_test top = open_gateway( you, { 0 } );
        REQUIRE( top.entries.size() == 2 );
        CHECK( top.entries[1].text == "Gateway: Cabin" );
        open_gateway( you, { 2, 1 } );
        CHECK( you.pos_abs() == cabin );

        // Carrying too much: no travel.
        you.setpos( here, start );
        you.set_value( "teleport_total_carried_volume", diag_value{ -1.0 } );
        Messages::clear_messages();
        open_gateway( you, { 2, 1 } );
        CHECK( you.pos_bub() == start );
        CHECK( count_messages( "You attempt to teleport to your destination, but your skin merely "
                               "tingles and nothing happens.  You're carrying too much." ) == 1 );
    }

    SECTION( "the slot menu offers travel and attuning" ) {
        store_destination( you, 1, cabin, "Cabin" );
        const cata_lua::menu_for_test slot = open_gateway( you, { 1, 0 } );
        REQUIRE( slot.entries.size() == 2 );
        CHECK( slot.entries[0].text == "Destination: Cabin" );
        CHECK( slot.entries[0].desc == "Teleport to Cabin." );
        CHECK( slot.entries[1].text == "Attune to Area" );
        CHECK( slot.entries[1].disabled.empty() );
    }
}

TEST_CASE( "mom_gateway_keeps_destinations_past_the_slot_count", "[lua][mindovermatter]" )
{
    if( !gateway_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::clear_menu_answers_for_test();
        clear_avatar();
        clear_map();
    } );
    // Level 0 holds one slot; slot 10 was attuned by the JSON version, at a higher level.
    avatar &you = gateway_caster( 0 );
    map &here = get_map();
    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_abs_ms tower = here.get_abs( start + tripoint::north * 4 );
    store_destination( you, 10, tower, "Tower" );
    you.set_value( "teleport_total_carried_volume", diag_value{ 1.0 } );

    const cata_lua::menu_for_test top = open_gateway( you, { 0 } );
    REQUIRE( top.entries.size() == 10 );
    CHECK( top.entries[0].disabled.empty() );
    for( size_t i = 1; i < 9; ++i ) {
        CAPTURE( i );
        CHECK( top.entries[i].disabled == "You cannot hold this many destinations." );
    }
    CHECK( top.entries[9].text == "Gateway: Tower" );
    CHECK( top.entries[9].disabled.empty() );
    CHECK( top.entries[9].key == '0' );

    const cata_lua::menu_for_test slot = open_gateway( you, { 10, 0 } );
    REQUIRE( slot.entries.size() == 2 );
    CHECK( slot.entries[0].disabled.empty() );
    CHECK_FALSE( slot.entries[1].disabled.empty() );

    // Travel still works.
    open_gateway( you, { 10, 1 } );
    CHECK( you.pos_abs() == tower );
}

TEST_CASE( "mom_dilated_gateway_lists_attuned_destinations", "[lua][mindovermatter]" )
{
    if( !gateway_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::clear_menu_answers_for_test();
        clear_avatar();
        clear_map();
    } );
    avatar &you = gateway_caster( 6 );
    map &here = get_map();
    const tripoint_bub_ms start = you.pos_bub();
    dialogue d( get_talker_for( you ), get_talker_for( you ) );
    std::string err;

    SECTION( "no destination, no menu" ) {
        cata_lua::set_menu_answers_for_test( {} );
        Messages::clear_messages();
        REQUIRE( cata_lua::run_handler( "mom.gateway.dilated", d, {}, &err ) );
        CHECK( count_messages( "You have not attuned to any destination." ) == 1 );
    }

    SECTION( "only attuned slots are listed, and the pick is where everyone goes" ) {
        const tripoint_abs_ms cabin = here.get_abs( start + tripoint::east * 5 );
        const tripoint_abs_ms tower = here.get_abs( start + tripoint::north * 4 );
        store_destination( you, 1, cabin, "Cabin" );
        store_destination( you, 3, tower, "Tower" );
        cata_lua::set_menu_answers_for_test( { 2 } );
        REQUIRE( cata_lua::run_handler( "mom.gateway.dilated", d, {}, &err ) );
        const cata_lua::menu_for_test menu = cata_lua::last_menu_for_test();
        REQUIRE( menu.entries.size() == 2 );
        CHECK( menu.entries[0].text == "Dilated Gateway: Cabin" );
        CHECK( menu.entries[1].text == "Dilated Gateway: Tower" );
        CHECK( menu.entries[1].key == '3' );
        CHECK( you.get_value( "dilated_gateway_location" ).tripoint() == tower );
        CHECK( you.pos_abs() == tower );
    }

    SECTION( "an adjacent creature goes too" ) {
        const tripoint_abs_ms cabin = here.get_abs( start + tripoint::east * 8 );
        store_destination( you, 1, cabin, "Cabin" );
        monster &zombie = spawn_test_monster( "mon_test_zombie", start + tripoint::south );
        cata_lua::set_menu_answers_for_test( { 1 } );
        REQUIRE( cata_lua::run_handler( "mom.gateway.dilated", d, {}, &err ) );
        // The zombie goes first and takes the tile, so the caster lands beside it.
        CHECK( rl_dist( you.pos_abs(), cabin ) <= 2 );
        CHECK( rl_dist( zombie.pos_abs(), cabin ) <= 2 );
    }
}

TEST_CASE( "mom_relocation_sends_wielded_items_to_an_attuned_destination",
           "[lua][mindovermatter]" )
{
    if( !gateway_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::clear_menu_answers_for_test();
        clear_avatar();
        clear_map();
    } );
    avatar &you = gateway_caster( 0 );
    map &here = get_map();
    const tripoint_bub_ms cabin_bub = you.pos_bub() + tripoint::east * 5;
    store_destination( you, 3, here.get_abs( cabin_bub ), "Cabin" );
    // The volume limit scales with this; MoM sets it when a power is channelled.
    you.set_value( "nether_attunement_power_scaling", diag_value{ 1.0 } );
    // Relocation's own level sets how much it can send: level 0 takes 1 L.
    you.magic->learn_spell( spell_teleport_relocation, you, true );
    item rock( itype_rock );
    you.wield( rock );
    REQUIRE( you.get_wielded_item() );

    cata_lua::set_menu_answers_for_test( { 1 } );
    dialogue d( get_talker_for( you ), nullptr );
    CHECK( EOC_TELEPORT_RELOCATION_PRE_CHECK->activate( d ) );
    const cata_lua::menu_for_test menu = cata_lua::last_menu_for_test();
    REQUIRE( menu.entries.size() == 1 );
    CHECK( menu.entries[0].text == "Item Portal: Cabin" );
    CHECK( menu.entries[0].key == '3' );
    CHECK_FALSE( you.get_wielded_item() );
    CHECK( here.has_items( cabin_bub ) );
}

TEST_CASE( "mom_gateway_power_opens_the_lua_menu", "[lua][mindovermatter]" )
{
    if( !gateway_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::clear_menu_answers_for_test();
        clear_avatar();
    } );
    avatar &you = gateway_caster( 4 );
    cata_lua::set_menu_answers_for_test( { 0 } );
    dialogue d( get_talker_for( you ), nullptr );
    CHECK( EOC_TELEPORT_GATEWAY_SELECTOR->activate( d ) );
    CHECK( cata_lua::last_menu_for_test().entries.size() == 3 );
    // The power's carried volume check ran first: nothing carried, so travel is allowed.
    CHECK( you.get_value( "teleport_total_carried_volume" ).dbl() == 1 );
}
