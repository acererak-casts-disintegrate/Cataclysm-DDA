#include <string>

#include "avatar.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "debug.h"
#include "dialogue.h"
#include "magic.h"
#include "math_parser.h"
#include "math_parser_diag_value.h"
#include "player_helpers.h"
#include "talker.h"
#include "type_id.h"

static const proficiency_id prof_concentration_basic( "prof_concentration_basic" );
static const proficiency_id prof_concentration_intermediate( "prof_concentration_intermediate" );
static const proficiency_id prof_concentration_master( "prof_concentration_master" );

static const skill_id skill_metaphysics( "metaphysics" );

static const spell_id spell_teleport_blink( "teleport_blink" );

static const trait_id trait_TELEPORTER( "TELEPORTER" );
static const trait_id trait_perk_clear_minded_channeling( "perk_clear_minded_channeling" );

static const vitamin_id vitamin_maintained_powers( "vitamin_maintained_powers" );

namespace
{

bool registry_active()
{
    return cata_lua::is_enabled() && cata_lua::has_query( "mom.success_modifier" );
}

// Effective skill for Blink before the clamp and the proficiency caps.
double effective_skill()
{
    const_dialogue d( get_const_talker_for( get_avatar() ), nullptr );
    d.set_value( "spell_id", spell_teleport_blink.str() );
    math_exp exp;
    REQUIRE( exp.parse( "psionic_power_success_formula_base_calc()" ) );
    return exp.eval( d );
}

double modifier_sum()
{
    const_dialogue d( get_const_talker_for( get_avatar() ), nullptr );
    std::string err;
    const double sum = cata_lua::eval_math( "mom.success_modifier", d,
    { diag_value{ spell_teleport_blink.str() } }, &err );
    INFO( err );
    CHECK( err.empty() );
    return sum;
}

bool try_load_modifiers( const std::string &code, std::string &err )
{
    return cata_lua::load_chunk_for_test( "test_mom_success", "success.lua",
                                          "local success = cata.get_service('mom.success_modifiers')\n" + code, &err );
}

void load_modifiers( const std::string &code )
{
    std::string err;
    const bool loaded = try_load_modifiers( code, err );
    CAPTURE( err );
    REQUIRE( loaded );
}

// Runs in a destructor, so it must not throw as a REQUIRE would.
void clean_up_modifiers()
{
    std::string err;
    try_load_modifiers( "for _, id in ipairs{ 'test.a', 'test.b', 'test.c' } do\n"
                        "    success.unregister(id)\n"
                        "end\n", err );
    clear_avatar();
}

// A psion whose effective skill for Blink sits well inside the 0 to 40 range.
avatar &psion()
{
    clear_avatar();
    avatar &you = get_avatar();
    you.set_mutation( trait_TELEPORTER );
    you.add_proficiency( prof_concentration_basic, true );
    you.add_proficiency( prof_concentration_intermediate, true );
    you.add_proficiency( prof_concentration_master, true );
    you.set_skill_level( skill_metaphysics, 2 );
    you.magic->learn_spell( spell_teleport_blink, you, true );
    you.vitamin_set( vitamin_maintained_powers, 0 );
    return you;
}

} // namespace

TEST_CASE( "mom_success_modifier_registry_sums_every_mod", "[lua][mindovermatter][psionics]" )
{
    if( !registry_active() ) {
        return; // Mind Over Matter or Lua is not loaded
    }
    avatar &you = psion();
    const on_out_of_scope cleanup( clean_up_modifiers );
    REQUIRE( modifier_sum() == Approx( 0 ) );
    const double before = effective_skill();
    REQUIRE( before > 5 );
    REQUIRE( before < 30 );

    SECTION( "modifiers add up, and one that returns nil adds nothing" ) {
        load_modifiers( "success.register('test.a', function() return 5 end)\n"
                        "success.register('test.b', function() return -1.5 end)\n"
                        "success.register('test.c', function() return nil end)\n" );
        CHECK( modifier_sum() == Approx( 3.5 ) );
        CHECK( effective_skill() == Approx( before + 3.5 ) );
    }
    SECTION( "a modifier changes the failure chance the game uses" ) {
        const spell &blink = you.magic->get_spell( spell_teleport_blink );
        const float fail_before = blink.spell_fail( you );
        load_modifiers( "success.register('test.a', function() return 4 end)\n" );
        const double skill = before + 4;
        CHECK( blink.spell_fail( you ) < fail_before );
        CHECK( blink.spell_fail( you ) == Approx( ( skill - 40 ) / 40 * ( skill - 40 ) / 40 ) );
    }
    SECTION( "a modifier gets the caster and the power's id" ) {
        load_modifiers( "success.register('test.a', function(ctx, spell_id)\n"
                        "    assert(ctx:is_query())\n"
                        "    assert(ctx:u():kind() == 'avatar')\n"
                        "    return spell_id == 'teleport_blink' and 2 or 0\n"
                        "end)\n" );
        CHECK( effective_skill() == Approx( before + 2 ) );
    }
    SECTION( "registering an id again replaces its modifier" ) {
        load_modifiers( "success.register('test.a', function() return 5 end)\n"
                        "success.register('test.a', function() return 1 end)\n" );
        CHECK( modifier_sum() == Approx( 1 ) );
    }
    SECTION( "unregistering removes a modifier" ) {
        load_modifiers( "success.register('test.a', function() return 5 end)\n"
                        "assert(success.unregister('test.a'))\n"
                        "assert(not success.unregister('test.a'))\n" );
        CHECK( modifier_sum() == Approx( 0 ) );
    }
    SECTION( "bad arguments are refused" ) {
        load_modifiers( "assert(not pcall(success.register, '', function() end))\n"
                        "assert(not pcall(success.register, 'test.a', 5))\n"
                        "assert(not pcall(success.register, nil, function() end))\n"
                        "assert(not pcall(success.unregister, ''))\n"
                        "assert(not pcall(success.unregister, nil))\n" );
    }
    SECTION( "a modifier can change the registry while the sum is worked out" ) {
        load_modifiers( "success.register('test.a', function()\n"
                        "    success.unregister('test.a')\n"
                        "    success.register('test.c', function() return 4 end)\n"
                        "    return 1\n"
                        "end)\n"
                        "success.register('test.b', function() return 2 end)\n" );
        CHECK( modifier_sum() == Approx( 3 ) );
        CHECK( modifier_sum() == Approx( 6 ) );
    }
    SECTION( "the Concentration proficiency cap applies after every modifier" ) {
        you.lose_proficiency( prof_concentration_master, true );
        you.lose_proficiency( prof_concentration_intermediate, true );
        you.lose_proficiency( prof_concentration_basic, true );
        load_modifiers( "success.register('test.a', function() return 100 end)\n" );
        const spell &blink = you.magic->get_spell( spell_teleport_blink );
        CHECK( effective_skill() > 40 );
        CHECK( blink.spell_fail( you ) == Approx( 0.16 ) ); // ( ( 24 - 40 ) / 40 ) ^ 2
    }
}

TEST_CASE( "mom_success_modifier_that_fails_is_reported_once",
           "[lua][mindovermatter][psionics]" )
{
    if( !registry_active() ) {
        return; // Mind Over Matter or Lua is not loaded
    }
    psion();
    const on_out_of_scope cleanup( clean_up_modifiers );
    const double before = effective_skill();
    const auto &[bad_body, reason] = GENERATE( table<std::string, std::string>( {
        { "error('no such thing')", "no such thing" },
        { "return '6'", "got string" },
        { "return true", "got boolean" },
        { "return 0 / 0", "got " },
        { "return math.huge", "got inf" },
        { "return -math.huge", "got -inf" },
        {
            "return setmetatable({}, { __tostring = function() error('unprintable') end })",
            "got table"
        }
    } ) );
    CAPTURE( bad_body );
    load_modifiers( "success.register('test.a', function() return 2 end)\n"
                    "success.register('test.b', function() " + bad_body + " end)\n"
                    "success.register('test.c', function() return 1 end)\n" );

    // No modifier counts in the evaluation that fails, even one that ran first.
    double during = 0;
    const std::string report = capture_debugmsg_during( [&during]() {
        during = effective_skill();
    } );
    CHECK( report.find( "success modifier 'test.b' failed and is now off" ) != std::string::npos );
    CHECK( report.find( reason ) != std::string::npos );
    CHECK( during == Approx( before ) );

    double after = 0;
    const std::string second_report = capture_debugmsg_during( [&after]() {
        after = effective_skill();
    } );
    CHECK( second_report.empty() );
    CHECK( after == Approx( before + 3 ) );
}

// Runs with --mods=mindovermatter,bombastic_perks.
TEST_CASE( "mom_clear_minded_channeling_perk", "[lua][mindovermatter][psionics]" )
{
    if( !registry_active() || !trait_perk_clear_minded_channeling.is_valid() ) {
        return; // Mind Over Matter, Bombastic Perks or Lua is not loaded
    }
    avatar &you = psion();
    const on_out_of_scope cleanup( []() {
        clear_avatar();
    } );
    const int maintained = GENERATE( 0, 2 );
    const int pain = GENERATE( 0, 20 );
    CAPTURE( maintained, pain );
    you.vitamin_set( vitamin_maintained_powers, maintained );
    you.set_pain( pain );
    you.reset(); // Pain lowers Intelligence, which the formula also reads.
    REQUIRE( you.vitamin_get( vitamin_maintained_powers ) == maintained );
    const double without_perk = effective_skill();
    CHECK( modifier_sum() == Approx( 0 ) );

    you.set_mutation( trait_perk_clear_minded_channeling );
    const double bonus = maintained == 0 || pain == 0 ? 6 : 0;
    CHECK( modifier_sum() == Approx( bonus ) );
    CHECK( effective_skill() == Approx( without_perk + bonus ) );
}
