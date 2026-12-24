#include <algorithm>
#include <list>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "item.h"
#include "magic_enchantment.h"
#include "math_parser_diag_value.h"
#include "mutation.h"
#include "player_helpers.h"
#include "talker.h"
#include "type_id.h"
#include "worldfactory.h"

// These run with --mods=bombastic_perks, alone or with the mods that add perks to it.

static const damage_type_id damage_stab( "stab" );

static const effect_on_condition_id
effect_on_condition_EOC_BOMBASTIC_PERKS_GRANT( "EOC_BOMBASTIC_PERKS_GRANT" );
static const effect_on_condition_id effect_on_condition_EOC_BOMBASTIC_PERKS_LEVEL_UP_MENU(
    "EOC_BOMBASTIC_PERKS_LEVEL_UP_MENU" );
static const effect_on_condition_id effect_on_condition_EOC_bombastic_perks_try_configure(
    "EOC_bombastic_perks_try_configure" );
static const effect_on_condition_id
effect_on_condition_EOC_on_kill_check_exp( "EOC_on_kill_check_exp" );

static const itype_id itype_spear_wood( "spear_wood" );

static const mod_id MOD_INFORMATION_magiclysm( "magiclysm" );

static const skill_id skill_stabbing( "stabbing" );
static const skill_id skill_swimming( "swimming" );

static const trait_id trait_MAGUS( "MAGUS" );
static const trait_id trait_perk_STR_UP( "perk_STR_UP" );
static const trait_id trait_perk_STR_UP_2( "perk_STR_UP_2" );
static const trait_id trait_perk_burning_bright( "perk_burning_bright" );
static const trait_id trait_perk_caster_level_up_magus( "perk_caster_level_up_magus" );
static const trait_id trait_perk_gymrat( "perk_gymrat" );
static const trait_id trait_perk_hauler( "perk_hauler" );
static const trait_id trait_perk_jugg( "perk_jugg" );
static const trait_id trait_perk_knifey( "perk_knifey" );
static const trait_id trait_perk_metamagic_widen( "perk_metamagic_widen" );
static const trait_id trait_perk_perk_menu( "perk_perk_menu" );
static const trait_id trait_perk_way_closedfist( "perk_way_closedfist" );
static const trait_id trait_perk_way_openpalm( "perk_way_openpalm" );

namespace
{

using menu = cata_lua::menu_for_test;
using entry = cata_lua::menu_for_test::entry;

bool menu_active()
{
    return cata_lua::is_enabled() && cata_lua::has_handler( "bombastic.open_menu" );
}

void set_var( const std::string &key, double value )
{
    get_avatar().set_value( key, value );
}

double var( const std::string &key )
{
    const diag_value *const value = get_avatar().maybe_get_value( key );
    return value != nullptr && value->is_dbl() ? value->dbl() : -1;
}

avatar &perk_character( int points )
{
    clear_avatar();
    set_var( "num_perks", points );
    set_var( "current_level", 0 );
    set_var( "available_exp", 0 );
    set_var( "used_exp", 0 );
    set_var( "exp_to_perk", 100 );
    set_var( "exp_per_level", 300 );
    set_var( "no_prerecs", 0 );
    set_var( "no_playstyle", 0 );
    set_var( "playstyle_cost", 3 );
    set_var( "no_notifications", 0 );
    avatar &you = get_avatar();
    you.set_mutation( trait_perk_perk_menu );
    return you;
}

// Tests that queue an effect start from an empty queue, and put the old one back after.
void clear_queue()
{
    get_avatar().queued_effect_on_conditions = queued_eocs();
    REQUIRE( get_avatar().queued_effect_on_conditions.empty() );
}

int queued( const effect_on_condition_id &eoc )
{
    const std::list<queued_eoc> &queue = get_avatar().queued_effect_on_conditions.list;
    return std::count_if( queue.begin(), queue.end(), [&eoc]( const queued_eoc & waiting ) {
        return waiting.eoc == eoc;
    } );
}

bool magiclysm_loaded()
{
    const std::vector<mod_id> &mods = world_generator->active_world->active_mod_order;
    return std::find( mods.begin(), mods.end(), MOD_INFORMATION_magiclysm ) != mods.end();
}

void clean_up()
{
    cata_lua::clear_menu_answers_for_test();
    clear_avatar();
}

// Runs a handler with these answers and returns the menu it stops at: the one left waiting
// for an answer.
menu menu_after( const std::string &handler, const std::vector<int> &answers )
{
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    std::string err;
    cata_lua::set_menu_answers_for_test( answers );
    CHECK_FALSE( cata_lua::run_handler( handler, d, {}, &err ) );
    CAPTURE( err );
    REQUIRE( err.find( "no test answer queued" ) != std::string::npos );
    return cata_lua::last_menu_for_test();
}

// Runs a handler that must finish with these answers.
void run_menu( const std::string &handler, const std::vector<int> &answers )
{
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    std::string err;
    cata_lua::set_menu_answers_for_test( answers );
    const bool ran = cata_lua::run_handler( handler, d, {}, &err );
    CAPTURE( err );
    REQUIRE( ran );
}

// The 1-based index of the entry whose text starts with `text`, or 0.
int find_entry( const menu &shown, const std::string &text, bool whole = false )
{
    const auto found = std::find_if( shown.entries.begin(), shown.entries.end(),
    [&]( const entry & e ) {
        return whole ? e.text == text : string_starts_with( e.text, text );
    } );
    return found == shown.entries.end() ? 0 : std::distance( shown.entries.begin(), found ) + 1;
}

struct perk_place {
    int page = 0;
    int index = 0;
    entry shown;
};

// Where the perk stands in the menu; page 0 if it is not listed.
perk_place find_perk( const trait_id &perk )
{
    const std::string name = perk->name();
    const menu front = menu_after( "bombastic.open_menu", {} );
    for( int page = 1; page <= static_cast<int>( front.entries.size() ); ++page ) {
        const std::string &text = front.entries[page - 1].text;
        // Pages end in "(available/all)"; what follows them does not.
        if( text.find( '/' ) == std::string::npos ) {
            break;
        }
        const menu shown = menu_after( "bombastic.open_menu", { page } );
        const int index = find_entry( shown, name, true );
        if( index != 0 ) {
            return { page, index, shown.entries[index - 1] };
        }
    }
    return {};
}

// Buys a perk, with the answers that leave every menu again.
void buy( const trait_id &perk )
{
    const perk_place place = find_perk( perk );
    CAPTURE( perk, place.shown.disabled );
    REQUIRE( place.page != 0 );
    REQUIRE( place.shown.disabled.empty() );
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    std::string err;
    cata_lua::set_menu_answers_for_test( { place.page, place.index, 1, 0, 0 } );
    // A page that is now empty closes by itself, so not every answer need be used.
    const bool ran = cata_lua::run_handler( "bombastic.open_menu", d, {}, &err );
    CAPTURE( err );
    REQUIRE( ran );
}

struct listed_perk {
    trait_id id;
    bool playstyle = false;
    // Whether a new character sees it.
    bool visible = false;
    trait_id upgrade_of;
};

// Every registered perk, and the pairs where only one rules out the other.
std::vector<listed_perk> all_perks( std::string &one_sided )
{
    std::string err;
    const bool loaded = cata_lua::load_chunk_for_test( "bombastic_perks", "probe.lua", R"lua(
        local registry = require("registry")
        cata.register_handler("test.bombastic_perk", function(ctx, args)
            local perk = registry.perks()[math.tointeger(args.index)]
            if not perk then
                return
            end
            local upgrade_of, one_sided = "", ""
            for _, need in ipairs(perk.needs) do
                upgrade_of = need.upgrades or upgrade_of
                for _, other_id in ipairs(need.excludes or {}) do
                    local mutual = false
                    for _, other in ipairs(registry.perks()) do
                        for _, other_need in ipairs(other.id == other_id and other.needs or {}) do
                            for _, id in ipairs(other_need.excludes or {}) do
                                mutual = mutual or id == perk.id
                            end
                        end
                    end
                    if not mutual then
                        one_sided = one_sided .. perk.id .. " excludes " .. other_id .. "; "
                    end
                end
            end
            ctx:set_context("id", perk.id)
            ctx:set_context("playstyle", perk.playstyle and 1 or 0)
            ctx:set_context("visible", (perk.visible == nil or perk.visible(ctx)) and 1 or 0)
            ctx:set_context("upgrade_of", upgrade_of)
            ctx:set_context("one_sided", one_sided)
        end)
    )lua", &err );
    CAPTURE( err );
    REQUIRE( loaded );
    std::vector<listed_perk> found;
    while( true ) {
        dialogue d( get_talker_for( get_avatar() ), nullptr );
        const double index = found.size() + 1;
        const bool ran = cata_lua::run_handler( "test.bombastic_perk", d,
        { { "index", diag_value{ index } } }, &err );
        CAPTURE( err );
        REQUIRE( ran );
        const diag_value *const id = d.maybe_get_value( "id" );
        if( id == nullptr ) {
            return found;
        }
        found.push_back( { trait_id( id->str() ), d.get_value( "playstyle" ) == 1,
                           d.get_value( "visible" ) == 1,
                           trait_id( d.get_value( "upgrade_of" ).str() ) } );
        one_sided += d.get_value( "one_sided" ).str();
    }
}

} // namespace

TEST_CASE( "bombastic_perks_all_can_be_taken", "[lua][bombastic_perks]" )
{
    if( !menu_active() ) {
        return; // Bombastic Perks or Lua is not loaded
    }
    const on_out_of_scope cleanup( clean_up );
    perk_character( 0 );
    std::string one_sided;
    const std::vector<listed_perk> perks = all_perks( one_sided );
    CHECK( one_sided.empty() );
    REQUIRE( perks.size() >= 95 );

    for( const listed_perk &perk : perks ) {
        CAPTURE( perk.id );
        REQUIRE( perk.id.is_valid() );
        avatar &you = perk_character( 20 );
        set_var( "no_prerecs", 1 );
        const perk_place place = find_perk( perk.id );
        CHECK( ( place.page != 0 ) == perk.visible );
        if( place.page == 0 ) {
            // Shown only to some characters; it must still be one that the menu can give.
            dialogue d( get_talker_for( you ), nullptr );
            d.set_value( "perk", perk.id.str() );
            effect_on_condition_EOC_BOMBASTIC_PERKS_GRANT->activate( d );
            CHECK( you.has_trait( perk.id ) );
            continue;
        }
        if( !perk.upgrade_of.is_empty() ) {
            CHECK_FALSE( place.shown.disabled.empty() );
            buy( perk.upgrade_of );
            CHECK( var( "num_perks" ) == 19 );
        }
        const double points = var( "num_perks" );
        buy( perk.id );
        CHECK( you.has_trait( perk.id ) );
        CHECK( var( "num_perks" ) == points - ( perk.playstyle ? 4 : 1 ) );
        CHECK( find_perk( perk.id ).page == 0 );
        if( !perk.upgrade_of.is_empty() ) {
            // The lesser perk does not come back on offer.
            CHECK( find_perk( perk.upgrade_of ).page == 0 );
        }
    }
}

TEST_CASE( "bombastic_perks_requirements", "[lua][bombastic_perks]" )
{
    if( !menu_active() ) {
        return; // Bombastic Perks or Lua is not loaded
    }
    const on_out_of_scope cleanup( clean_up );
    avatar &you = perk_character( 5 );

    SECTION( "a skill, with the character's own level" ) {
        you.set_skill_level( skill_swimming, 1 );
        const perk_place locked = find_perk( trait_perk_gymrat );
        CHECK( locked.shown.disabled == "You do not meet the requirements." );
        CHECK( locked.shown.desc.find( "3 (yours is 1)" ) != std::string::npos );
        // Choosing it anyway does nothing.
        run_menu( "bombastic.open_menu", { locked.page, locked.index, 0 } );
        CHECK_FALSE( you.has_trait( trait_perk_gymrat ) );

        you.set_skill_level( skill_swimming, 3 );
        const perk_place open = find_perk( trait_perk_gymrat );
        CHECK( open.shown.disabled.empty() );
        CHECK( open.index < locked.index );
    }

    SECTION( "turning requirements off and on again" ) {
        CHECK_FALSE( find_perk( trait_perk_gymrat ).shown.disabled.empty() );
        const int settings = find_entry( menu_after( "bombastic.open_menu", {} ), "Settings" );
        const int row = find_entry( menu_after( "bombastic.open_menu", { settings } ),
                                    "Perk requirements: on" );
        REQUIRE( row != 0 );
        run_menu( "bombastic.open_menu", { settings, row, 0, 0 } );
        CHECK( var( "no_prerecs" ) == 1 );
        CHECK( find_perk( trait_perk_gymrat ).shown.disabled.empty() );
        // An upgrade still needs the perk it replaces.
        CHECK_FALSE( find_perk( trait_perk_STR_UP_2 ).shown.disabled.empty() );
        run_menu( "bombastic.open_menu", { settings, row, 0, 0 } );
        CHECK( var( "no_prerecs" ) == 0 );
        CHECK_FALSE( find_perk( trait_perk_gymrat ).shown.disabled.empty() );
    }

    SECTION( "perks that rule each other out" ) {
        you.set_mutation( trait_perk_way_openpalm );
        const perk_place place = find_perk( trait_perk_way_closedfist );
        CHECK_FALSE( place.shown.disabled.empty() );
        CHECK( place.shown.desc.find( "Cannot be combined with " ) != std::string::npos );
    }

    SECTION( "upgrades" ) {
        you.set_mutation( trait_perk_STR_UP );
        CHECK( find_perk( trait_perk_STR_UP_2 ).shown.disabled.empty() );
        CHECK( find_perk( trait_perk_STR_UP ).page == 0 );
    }

    SECTION( "Magiclysm's perks" ) {
        CHECK( ( find_perk( trait_perk_metamagic_widen ).page != 0 ) == magiclysm_loaded() );
        if( magiclysm_loaded() ) {
            CHECK( find_perk( trait_perk_caster_level_up_magus ).page == 0 );
            you.set_mutation( trait_MAGUS );
            CHECK( find_perk( trait_perk_caster_level_up_magus ).shown.disabled.empty() );
        }
    }
}

TEST_CASE( "bombastic_perks_price", "[lua][bombastic_perks]" )
{
    if( !menu_active() ) {
        return; // Bombastic Perks or Lua is not loaded
    }
    const on_out_of_scope cleanup( clean_up );
    avatar &you = perk_character( 3 );

    SECTION( "too few points" ) {
        CHECK( find_perk( trait_perk_hauler ).shown.disabled.empty() );
        CHECK( find_perk( trait_perk_jugg ).shown.disabled ==
               "It costs 4 perk points and you have 3." );
        set_var( "playstyle_cost", 2 );
        CHECK( find_perk( trait_perk_jugg ).shown.disabled.empty() );
        buy( trait_perk_jugg );
        CHECK( you.has_trait( trait_perk_jugg ) );
        CHECK( var( "num_perks" ) == 0 );
        CHECK( find_perk( trait_perk_hauler ).shown.disabled ==
               "It costs 1 perk point and you have 0." );
    }

    SECTION( "going back from the question buys nothing" ) {
        const perk_place place = find_perk( trait_perk_hauler );
        for( const int answer : {
                 0, 2
             } ) {
            CAPTURE( answer );
            run_menu( "bombastic.open_menu", { place.page, place.index, answer, 0, 0 } );
            CHECK_FALSE( you.has_trait( trait_perk_hauler ) );
            CHECK( var( "num_perks" ) == 3 );
        }
    }

    SECTION( "the page keeps its place after a purchase" ) {
        const perk_place place = find_perk( trait_perk_hauler );
        const menu shown = menu_after( "bombastic.open_menu", { place.page, place.index, 1 } );
        CHECK( shown.selected == place.index );
        CHECK( you.has_trait( trait_perk_hauler ) );
    }

    SECTION( "playstyle perks turned off" ) {
        set_var( "no_playstyle", 1 );
        CHECK( find_perk( trait_perk_jugg ).page == 0 );
        CHECK( find_perk( trait_perk_hauler ).page != 0 );
    }

    SECTION( "Mind Over Matter's playstyle perks follow the same settings" ) {
        if( trait_perk_burning_bright.is_valid() ) {
            set_var( "no_prerecs", 1 );
            CHECK( find_perk( trait_perk_burning_bright ).shown.disabled ==
                   "It costs 4 perk points and you have 3." );
            set_var( "no_playstyle", 1 );
            CHECK( find_perk( trait_perk_burning_bright ).page == 0 );
        }
    }
}

TEST_CASE( "bombastic_perks_setup", "[lua][bombastic_perks]" )
{
    if( !menu_active() ) {
        return; // Bombastic Perks or Lua is not loaded
    }
    const on_out_of_scope cleanup( clean_up );
    clear_avatar();
    avatar &you = get_avatar();
    REQUIRE_FALSE( you.has_trait( trait_perk_perk_menu ) );
    const restore_on_out_of_scope restore_queue( you.queued_effect_on_conditions );
    clear_queue();

    SECTION( "starting with the defaults" ) {
        run_menu( "bombastic.setup", { 1 } );
        CHECK( you.has_trait( trait_perk_perk_menu ) );
        CHECK( var( "num_perks" ) == 0 );
        CHECK( var( "exp_to_perk" ) == 100 );
        CHECK( var( "exp_per_level" ) == 300 );
        CHECK( var( "playstyle_cost" ) == 3 );
    }

    SECTION( "changing a setting first" ) {
        const menu shown = menu_after( "bombastic.setup", {} );
        const int step = find_entry( shown, "Added for each further level: 300 XP" );
        const int playstyle = find_entry( shown, "Playstyle perks: on" );
        REQUIRE( step != 0 );
        REQUIRE( playstyle != 0 );
        const int large = find_entry( menu_after( "bombastic.setup", { step } ), "Large" );
        REQUIRE( large != 0 );
        run_menu( "bombastic.setup", { step, large, playstyle, 1 } );
        CHECK( you.has_trait( trait_perk_perk_menu ) );
        CHECK( var( "exp_per_level" ) == 1000 );
        CHECK( var( "no_playstyle" ) == 1 );
    }

    SECTION( "leaving asks again in 30 seconds" ) {
        run_menu( "bombastic.setup", { 0 } );
        CHECK_FALSE( you.has_trait( trait_perk_perk_menu ) );
        REQUIRE( queued( effect_on_condition_EOC_bombastic_perks_try_configure ) == 1 );
        CHECK( you.queued_effect_on_conditions.top().time == calendar::turn + 30_seconds );
    }
}

TEST_CASE( "bombastic_perks_levels", "[lua][bombastic_perks]" )
{
    if( !menu_active() ) {
        return; // Bombastic Perks or Lua is not loaded
    }
    const on_out_of_scope cleanup( clean_up );
    avatar &you = perk_character( 0 );
    const restore_on_out_of_scope restore_queue( you.queued_effect_on_conditions );
    clear_queue();
    const auto gain = [&you]( double exp ) {
        set_var( "available_exp", exp );
        dialogue d( get_talker_for( you ), nullptr );
        std::string err;
        const bool ran = cata_lua::run_handler( "bombastic.gain_levels", d, {}, &err );
        CAPTURE( err );
        REQUIRE( ran );
    };

    SECTION( "not enough" ) {
        gain( 99 );
        CHECK( var( "current_level" ) == 0 );
        CHECK( var( "available_exp" ) == 99 );
        CHECK( you.queued_effect_on_conditions.empty() );
    }

    SECTION( "exactly enough" ) {
        gain( 100 );
        CHECK( var( "current_level" ) == 1 );
        CHECK( var( "num_perks" ) == 1 );
        CHECK( var( "available_exp" ) == 0 );
        CHECK( var( "used_exp" ) == 100 );
        CHECK( var( "exp_to_perk" ) == 400 );
    }

    SECTION( "several levels from one kill" ) {
        // 100 + 400 + 700, and 50 left over.
        gain( 1250 );
        CHECK( var( "current_level" ) == 3 );
        CHECK( var( "num_perks" ) == 3 );
        CHECK( var( "available_exp" ) == 50 );
        CHECK( var( "used_exp" ) == 1200 );
        CHECK( var( "exp_to_perk" ) == 1000 );
    }

    SECTION( "free levels come one for each kill" ) {
        set_var( "exp_to_perk", 0 );
        set_var( "exp_per_level", 0 );
        gain( 10 );
        CHECK( var( "current_level" ) == 1 );
        CHECK( var( "available_exp" ) == 10 );
    }

    SECTION( "the menu opens once, after the kills" ) {
        gain( 100 );
        gain( 400 );
        CHECK( var( "current_level" ) == 2 );
        REQUIRE( queued( effect_on_condition_EOC_BOMBASTIC_PERKS_LEVEL_UP_MENU ) == 1 );
        const restore_on_out_of_scope restore_turn( calendar::turn );
        calendar::turn += 1_seconds;
        cata_lua::set_menu_answers_for_test( { 0 } );
        effect_on_conditions::process_effect_on_conditions( you );
        CHECK( string_starts_with( cata_lua::last_menu_for_test().title, "Bombastic Perks" ) );
        CHECK( you.queued_effect_on_conditions.empty() );
        gain( 700 );
        CHECK( queued( effect_on_condition_EOC_BOMBASTIC_PERKS_LEVEL_UP_MENU ) == 1 );
    }

    SECTION( "no menu when it is turned off" ) {
        set_var( "no_notifications", 1 );
        gain( 100 );
        CHECK( var( "current_level" ) == 1 );
        CHECK( you.queued_effect_on_conditions.empty() );
    }

    SECTION( "the kill event counts the character's experience" ) {
        set_var( "used_exp", -100 );
        dialogue d( get_talker_for( you ), nullptr );
        REQUIRE( effect_on_condition_EOC_on_kill_check_exp->activate( d ) );
        CHECK( var( "current_level" ) == 1 );
        CHECK( var( "used_exp" ) == 0 );
    }
}

TEST_CASE( "bombastic_perks_defense_mode_weapon_perks", "[lua][bombastic_perks]" )
{
    if( !menu_active() || !trait_perk_knifey.is_valid() ) {
        return; // Bombastic Perks, Defense Mode or Lua is not loaded
    }
    const on_out_of_scope cleanup( clean_up );
    avatar &you = perk_character( 1 );
    buy( trait_perk_knifey );
    CHECK( you.enchantment_cache->get_damage_add( damage_stab ) == 0 );
    item spear( itype_spear_wood );
    REQUIRE( spear.melee_skill() == skill_stabbing );
    you.wield( spear );
    you.recalculate_enchantment_cache();
    CHECK( you.enchantment_cache->get_damage_add( damage_stab ) == 5 );
}
