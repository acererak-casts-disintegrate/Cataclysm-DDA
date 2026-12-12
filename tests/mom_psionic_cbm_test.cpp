#include <string>

#include "avatar.h"
#include "bionics.h"
#include "cata_catch.h"
#include "character.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "math_parser.h"
#include "math_parser_diag_value.h"
#include "player_helpers.h"
#include "talker.h"
#include "type_id.h"
#include "units.h"

// Mind Over Matter content: these tests only run with --mods=mindovermatter.

static const bionic_id bio_psi_cortical_mesh( "bio_psi_cortical_mesh" );
static const bionic_id bio_psi_electronoetic_coupler( "bio_psi_electronoetic_coupler" );
static const bionic_id bio_psi_noetic_coprocessor( "bio_psi_noetic_coprocessor" );

static const effect_on_condition_id
EOC_PSI_CAPACITOR_ACTIVATE( "EOC_PSI_CAPACITOR_ACTIVATE" );
static const effect_on_condition_id
EOC_PSI_ELECTRONOETIC_COUPLER_DIVERT( "EOC_PSI_ELECTRONOETIC_COUPLER_DIVERT" );

static const efftype_id effect_noetic_resilience( "effect_noetic_resilience" );
static const efftype_id effect_psi_capacitor_armed( "effect_psi_capacitor_armed" );
static const efftype_id effect_psi_capacitor_cooldown( "effect_psi_capacitor_cooldown" );
static const efftype_id effect_winded( "winded" );

static const jmath_func_id
psionic_power_success_formula_modifiers( "psionic_power_success_formula_modifiers" );

static const proficiency_id prof_concentration_basic( "prof_concentration_basic" );

static const skill_id skill_metaphysics( "metaphysics" );

static const trait_id trait_PSI_EXTENDED_CHANNELING_active( "PSI_EXTENDED_CHANNELING_active" );
static const trait_id trait_PSI_TORRENTIAL_CHANNELING_active( "PSI_TORRENTIAL_CHANNELING_active" );
static const trait_id trait_TELEKINETIC( "TELEKINETIC" );

static const vitamin_id vitamin_psionic_drain( "vitamin_psionic_drain" );

static double eval_u( const std::string &expr )
{
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    math_exp exp;
    REQUIRE( exp.parse( expr ) );
    return exp.eval( d );
}

static bool mom_loaded()
{
    return psionic_power_success_formula_modifiers.is_valid();
}

TEST_CASE( "mom_nether_attunement_eases_channeling", "[mindovermatter][psionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    const std::string modifiers = "psionic_power_success_formula_modifiers()";

    SECTION( "no attunement gives no bonus" ) {
        you.vitamin_set( vitamin_psionic_drain, 0 );
        CHECK( eval_u( modifiers ) == Approx( 0 ) );
    }
    SECTION( "bonus scales with attunement and is capped" ) {
        you.vitamin_set( vitamin_psionic_drain, 60 );
        CHECK( eval_u( modifiers ) == Approx( 6 ) );
        you.vitamin_set( vitamin_psionic_drain, 200 );
        CHECK( eval_u( modifiers ) == Approx( 12 ) );
    }
    SECTION( "training lowers the bonus" ) {
        you.add_proficiency( prof_concentration_basic, true );
        you.vitamin_set( vitamin_psionic_drain, 60 );
        CHECK( eval_u( modifiers ) == Approx( 4 ) );
    }
    SECTION( "torrential channeling doubles the bonus" ) {
        you.set_mutation( trait_PSI_TORRENTIAL_CHANNELING_active );
        you.vitamin_set( vitamin_psionic_drain, 60 );
        CHECK( eval_u( modifiers ) == Approx( 12 ) );
        you.vitamin_set( vitamin_psionic_drain, 250 );
        CHECK( eval_u( modifiers ) == Approx( 20 ) );
    }
    SECTION( "noetic resilience halves the bonus" ) {
        you.add_effect( effect_noetic_resilience, 1_hours );
        you.vitamin_set( vitamin_psionic_drain, 60 );
        CHECK( eval_u( modifiers ) == Approx( 3 ) );
    }
    SECTION( "extended channeling adds its own bonus" ) {
        you.set_mutation( trait_PSI_EXTENDED_CHANNELING_active );
        you.vitamin_set( vitamin_psionic_drain, 60 );
        CHECK( eval_u( modifiers ) == Approx( 6 + 8 + you.get_skill_level( skill_metaphysics ) ) );
    }
}

TEST_CASE( "mom_concentration_cbms", "[mindovermatter][psionics][bionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    you.set_mutation( trait_TELEKINETIC );
    you.set_max_power_level( 100_kJ );
    you.set_power_level( 100_kJ );
    const std::string capacity = "concentration_calculations()";

    SECTION( "the coprocessor adds one point of concentration while powered" ) {
        const double before = eval_u( capacity );
        give_and_activate_bionic( you, bio_psi_noetic_coprocessor );
        CHECK( eval_u( capacity ) == Approx( before + 1 ) );
        for( size_t i = 0; i < you.my_bionics->size(); i++ ) {
            bionic &bio = you.bionic_at_index( i );
            if( bio.id == bio_psi_noetic_coprocessor ) {
                REQUIRE( you.deactivate_bionic( bio ) );
            }
        }
        CHECK( eval_u( capacity ) == Approx( before ) );
    }
    SECTION( "the isolation mesh recovers concentration lost to being winded" ) {
        you.add_effect( effect_winded, 1_minutes );
        const double winded = eval_u( capacity );
        give_and_activate_bionic( you, bio_psi_cortical_mesh );
        CHECK( eval_u( capacity ) == Approx( winded + 1 ) );
    }
}

TEST_CASE( "mom_electronoetic_coupler_charges_bionic_power", "[mindovermatter][psionics][bionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    you.set_max_power_level( 10_kJ );
    you.set_power_level( 1_kJ );
    give_and_activate_bionic( you, bio_psi_electronoetic_coupler );
    you.set_power_level( 0_kJ );
    you.set_value( "electrokin_personal_battery_power_count", 4 );
    dialogue d( get_talker_for( you ), nullptr );
    EOC_PSI_ELECTRONOETIC_COUPLER_DIVERT->activate( d );
    CHECK( units::to_joule( you.get_power_level() ) == Approx( 3000 ) );
    CHECK( you.get_value( "electrokin_personal_battery_power_count" ).dbl() == Approx( 0 ) );
}

TEST_CASE( "mom_emergency_capacitor_arms_once", "[mindovermatter][psionics][bionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    you.set_mutation( trait_TELEKINETIC );
    dialogue d( get_talker_for( you ), nullptr );
    EOC_PSI_CAPACITOR_ACTIVATE->activate( d );
    CHECK( you.has_effect( effect_psi_capacitor_armed ) );
    CHECK( you.has_effect( effect_psi_capacitor_cooldown ) );
}
