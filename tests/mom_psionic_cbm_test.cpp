#include <string>

#include "avatar.h"
#include "bionics.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "character.h"
#include "dialogue.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "item.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "math_parser.h"
#include "math_parser_diag_value.h"
#include "player_helpers.h"
#include "talker.h"
#include "type_id.h"
#include "units.h"

// Mind Over Matter content: these tests only run with --mods=mindovermatter.

static const bionic_id bio_psi_cortical_mesh( "bio_psi_cortical_mesh" );
static const bionic_id bio_psi_electronoetic_coupler( "bio_psi_electronoetic_coupler" );
static const bionic_id bio_psi_feedback_shunt( "bio_psi_feedback_shunt" );
static const bionic_id bio_psi_matrix_resonator( "bio_psi_matrix_resonator" );
static const bionic_id bio_psi_noetic_coprocessor( "bio_psi_noetic_coprocessor" );
static const bionic_id bio_psi_pattern_cache( "bio_psi_pattern_cache" );

static const effect_on_condition_id
EOC_PSI_CAPACITOR_ACTIVATE( "EOC_PSI_CAPACITOR_ACTIVATE" );
static const effect_on_condition_id
EOC_PSI_ELECTRONOETIC_COUPLER_DIVERT( "EOC_PSI_ELECTRONOETIC_COUPLER_DIVERT" );
static const effect_on_condition_id
EOC_PSI_PATTERN_CACHE_ADJUSTMENT( "EOC_PSI_PATTERN_CACHE_ADJUSTMENT" );
static const effect_on_condition_id EOC_PSI_PATTERN_CACHE_PRIME( "EOC_PSI_PATTERN_CACHE_PRIME" );
static const effect_on_condition_id
EOC_PSI_PATTERN_CACHE_RECORD( "EOC_PSI_PATTERN_CACHE_RECORD" );
static const effect_on_condition_id
EOC_PSI_PRECOG_BUFFER_PROCESS( "EOC_PSI_PRECOG_BUFFER_PROCESS" );
static const effect_on_condition_id
EOC_PSI_PRECOG_BUFFER_TRIGGER( "EOC_PSI_PRECOG_BUFFER_TRIGGER" );
static const effect_on_condition_id
EOC_PSI_RESONATOR_BOOST_TELEKINETIC( "EOC_PSI_RESONATOR_BOOST_TELEKINETIC" );
static const effect_on_condition_id EOC_PSI_RESONATOR_EJECT( "EOC_PSI_RESONATOR_EJECT" );
static const effect_on_condition_id
EOC_PSI_RESONATOR_LOAD_TELEKINETIC( "EOC_PSI_RESONATOR_LOAD_TELEKINETIC" );
static const effect_on_condition_id
EOC_PSI_SHUNT_ABSORB_MINOR( "EOC_PSI_SHUNT_ABSORB_MINOR" );
static const effect_on_condition_id
EOC_PSI_SHUNT_ABSORB_MODERATE( "EOC_PSI_SHUNT_ABSORB_MODERATE" );
static const effect_on_condition_id
EOC_PSI_SHUNT_ABSORB_SEVERE( "EOC_PSI_SHUNT_ABSORB_SEVERE" );
static const effect_on_condition_id
EOC_PSI_SHUNT_CAN_INTERCEPT_MINOR( "EOC_PSI_SHUNT_CAN_INTERCEPT_MINOR" );
static const effect_on_condition_id
EOC_PSI_SHUNT_CAN_INTERCEPT_MODERATE( "EOC_PSI_SHUNT_CAN_INTERCEPT_MODERATE" );
static const effect_on_condition_id
EOC_PSI_SHUNT_CAN_INTERCEPT_SEVERE( "EOC_PSI_SHUNT_CAN_INTERCEPT_SEVERE" );

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_clair_premonition( "effect_clair_premonition" );
static const efftype_id effect_kelvinist_anti_cold( "effect_kelvinist_anti_cold" );
static const efftype_id
effect_nether_attunement_pyrokinetic_fog( "effect_nether_attunement_pyrokinetic_fog" );
static const efftype_id effect_noetic_resilience( "effect_noetic_resilience" );
static const efftype_id effect_psi_capacitor_armed( "effect_psi_capacitor_armed" );
static const efftype_id effect_psi_capacitor_cooldown( "effect_psi_capacitor_cooldown" );
static const efftype_id effect_psi_pattern_primed( "effect_psi_pattern_primed" );
static const efftype_id effect_psi_precog_foresight( "effect_psi_precog_foresight" );
static const efftype_id effect_psi_precog_stored( "effect_psi_precog_stored" );
static const efftype_id effect_psi_shunt_cooldown( "effect_psi_shunt_cooldown" );
static const efftype_id effect_psionic_overload( "psionic_overload" );
static const efftype_id effect_teleport_warper_combat( "effect_teleport_warper_combat" );
static const efftype_id effect_winded( "winded" );

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_matrix_crystal_telekinesis( "matrix_crystal_telekinesis" );

static const jmath_func_id
psionic_power_success_formula_modifiers( "psionic_power_success_formula_modifiers" );

static const proficiency_id prof_concentration_basic( "prof_concentration_basic" );

static const skill_id skill_metaphysics( "metaphysics" );

static const spell_id spell_kelvinist_anti_cold( "kelvinist_anti_cold" );
static const spell_id spell_telekinetic_pull( "telekinetic_pull" );
static const spell_id spell_teleport_warper_combat( "teleport_warper_combat" );

static const trait_id trait_CLAIRSENTIENT( "CLAIRSENTIENT" );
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

// Installs a toggled bionic and switches it on without running its activation effects.
static void give_powered_bionic( Character &you, const bionic_id &bioid )
{
    you.add_bionic( bioid );
    for( size_t i = 0; i < you.my_bionics->size(); i++ ) {
        bionic &bio = you.bionic_at_index( i );
        if( bio.id == bioid ) {
            bio.powered = true;
        }
    }
    REQUIRE( you.has_active_bionic( bioid ) );
}

TEST_CASE( "mom_feedback_shunt_absorbs_backlash", "[mindovermatter][psionics][bionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    you.set_mutation( trait_TELEKINETIC );
    you.set_max_power_level( 200_kJ );
    you.set_power_level( 200_kJ );
    give_and_activate_bionic( you, bio_psi_feedback_shunt );
    you.set_power_level( 100_kJ );
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "minor backlash costs 10 kJ and never starts the recovery period" ) {
        REQUIRE( EOC_PSI_SHUNT_CAN_INTERCEPT_MINOR->test_condition( d ) );
        EOC_PSI_SHUNT_ABSORB_MINOR->activate( d );
        CHECK( units::to_kilojoule( you.get_power_level() ) == 90 );
        CHECK_FALSE( you.has_effect( effect_psi_shunt_cooldown ) );
    }
    SECTION( "moderate backlash costs 25 kJ and blocks all but minor interceptions" ) {
        REQUIRE( EOC_PSI_SHUNT_CAN_INTERCEPT_MODERATE->test_condition( d ) );
        EOC_PSI_SHUNT_ABSORB_MODERATE->activate( d );
        CHECK( units::to_kilojoule( you.get_power_level() ) == 75 );
        CHECK( you.has_effect( effect_psi_shunt_cooldown ) );
        CHECK_FALSE( EOC_PSI_SHUNT_CAN_INTERCEPT_MODERATE->test_condition( d ) );
        CHECK_FALSE( EOC_PSI_SHUNT_CAN_INTERCEPT_SEVERE->test_condition( d ) );
        CHECK( EOC_PSI_SHUNT_CAN_INTERCEPT_MINOR->test_condition( d ) );
    }
    SECTION( "severe backlash costs 75 kJ and overloads the user" ) {
        REQUIRE( EOC_PSI_SHUNT_CAN_INTERCEPT_SEVERE->test_condition( d ) );
        EOC_PSI_SHUNT_ABSORB_SEVERE->activate( d );
        CHECK( units::to_kilojoule( you.get_power_level() ) == 25 );
        CHECK( you.has_effect( effect_psi_shunt_cooldown ) );
        CHECK( you.has_effect( effect_psionic_overload ) );
    }
    SECTION( "a consequence is absorbed while power lasts and lands once it runs short" ) {
        you.vitamin_set( vitamin_psionic_drain, 30 );
        // Difficulty 40 makes the consequence roll certain.
        you.set_value( "latest_channeled_power_difficulty", 40 );
        const cata_lua::arg_map nosebleed_args = { { "id", diag_value{ std::string( "nosebleed" ) } } };
        REQUIRE( cata_lua::run_handler( "mom.nether_attunement.check_consequence", d, nosebleed_args ) );
        CHECK( units::to_kilojoule( you.get_power_level() ) == 90 );
        CHECK_FALSE( you.has_effect( effect_bleed ) );
        you.set_power_level( 5_kJ );
        CHECK_FALSE( EOC_PSI_SHUNT_CAN_INTERCEPT_MINOR->test_condition( d ) );
        REQUIRE( cata_lua::run_handler( "mom.nether_attunement.check_consequence", d, nosebleed_args ) );
        CHECK( units::to_kilojoule( you.get_power_level() ) == 5 );
        CHECK( you.has_effect( effect_bleed ) );
    }
}

TEST_CASE( "mom_matrix_resonator_socket", "[mindovermatter][psionics][bionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    you.set_mutation( trait_TELEKINETIC );
    REQUIRE( you.wear_item( item( itype_backpack ), false ) );
    you.i_add( item( itype_matrix_crystal_telekinesis ) );
    give_powered_bionic( you, bio_psi_matrix_resonator );
    dialogue d( get_talker_for( you ), nullptr );

    REQUIRE( EOC_PSI_RESONATOR_LOAD_TELEKINETIC->test_condition( d ) );
    EOC_PSI_RESONATOR_LOAD_TELEKINETIC->activate( d );
    CHECK_FALSE( you.has_amount( itype_matrix_crystal_telekinesis, 1 ) );
    CHECK( you.get_value( "psi_resonator_school" ).str() == "TELEKINETIC" );
    CHECK_FALSE( EOC_PSI_RESONATOR_LOAD_TELEKINETIC->test_condition( d ) );

    SECTION( "a loaded crystal raises its school by two levels" ) {
        const double before = eval_u( "u_school_level_adjustment('TELEKINETIC')" );
        EOC_PSI_RESONATOR_BOOST_TELEKINETIC->activate( d );
        CHECK( eval_u( "u_school_level_adjustment('TELEKINETIC')" ) == Approx( before + 2 ) );
    }
    SECTION( "wielding a crystal of the same school suppresses the bonus" ) {
        item crystal( itype_matrix_crystal_telekinesis );
        REQUIRE( you.wield( crystal ) );
        CHECK_FALSE( EOC_PSI_RESONATOR_BOOST_TELEKINETIC->test_condition( d ) );
    }
    SECTION( "ejecting returns the crystal undamaged" ) {
        EOC_PSI_RESONATOR_EJECT->activate( d );
        CHECK( you.has_amount( itype_matrix_crystal_telekinesis, 1 ) );
        CHECK( you.maybe_get_value( "psi_resonator_school" ) == nullptr );
        CHECK_FALSE( EOC_PSI_RESONATOR_BOOST_TELEKINETIC->test_condition( d ) );
    }
}

TEST_CASE( "mom_pattern_cache_prepares_a_power", "[mindovermatter][psionics][bionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    you.set_mutation( trait_TELEKINETIC );
    you.magic->learn_spell( spell_telekinetic_pull, you, true );
    you.add_bionic( bio_psi_pattern_cache );
    you.set_max_power_level( 10_kJ );
    you.set_power_level( 10_kJ );

    dialogue cast( get_talker_for( you ), nullptr );
    cast.set_value( "spell", spell_telekinetic_pull.str() );
    cast.set_value( "school", std::string( "TELEKINETIC" ) );
    EOC_PSI_PATTERN_CACHE_RECORD->activate( cast );
    CHECK( you.get_value( "psi_cache_last_spell" ).str() == spell_telekinetic_pull.str() );

    dialogue d( get_talker_for( you ), nullptr );
    EOC_PSI_PATTERN_CACHE_PRIME->activate( d );
    REQUIRE( you.has_effect( effect_psi_pattern_primed ) );

    spell &sp = you.magic->get_spell( spell_telekinetic_pull );
    const int base_time = sp.casting_time( you );
    const int base_difficulty = sp.get_difficulty( you );
    EOC_PSI_PATTERN_CACHE_ADJUSTMENT->activate( d );
    CHECK( sp.casting_time( you ) == base_time / 2 );
    CHECK( sp.get_difficulty( you ) == base_difficulty - 3 );

    // Using the power clears the pattern.
    EOC_PSI_PATTERN_CACHE_RECORD->activate( cast );
    CHECK_FALSE( you.has_effect( effect_psi_pattern_primed ) );
}

TEST_CASE( "mom_precognitive_buffer", "[mindovermatter][psionics][bionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    you.set_mutation( trait_CLAIRSENTIENT );
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "no prediction is stored without Premonition or Combat Sense" ) {
        for( int i = 0; i < 200; i++ ) {
            EOC_PSI_PRECOG_BUFFER_PROCESS->activate( d );
        }
        CHECK_FALSE( you.has_effect( effect_psi_precog_stored ) );
    }
    SECTION( "two minutes of Premonition store one prediction" ) {
        you.add_effect( effect_clair_premonition, 1_hours );
        for( int i = 0; i < 119; i++ ) {
            EOC_PSI_PRECOG_BUFFER_PROCESS->activate( d );
        }
        CHECK_FALSE( you.has_effect( effect_psi_precog_stored ) );
        EOC_PSI_PRECOG_BUFFER_PROCESS->activate( d );
        CHECK( you.has_effect( effect_psi_precog_stored ) );
    }
    SECTION( "taking damage spends the prediction for a burst of evasion" ) {
        you.add_effect( effect_psi_precog_stored, 1_turns, true );
        dialogue hit( get_talker_for( you ), nullptr );
        hit.set_value( "damage", 5.0 );
        EOC_PSI_PRECOG_BUFFER_TRIGGER->activate( hit );
        CHECK_FALSE( you.has_effect( effect_psi_precog_stored ) );
        REQUIRE( you.has_effect( effect_psi_precog_foresight ) );
        you.recalculate_enchantment_cache();
        CHECK( you.enchantment_cache->modify_value( enchant_vals::mod::EVASION, 0.0 ) ==
               Approx( 0.2 ) );
    }
}

// MoM's melee powers used the generic MELEE_DAMAGE enchantment value, which
// 0.I applies only to damage types a weapon lacks, so they added nothing to an
// ordinary hit.  They now use melee_damage_bonus for bash, cut and stab.
TEST_CASE( "mom_warp_combat_raises_melee_damage", "[mindovermatter][psionics][melee]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    clear_avatar();
    avatar &you = get_avatar();
    you.set_value( "nether_attunement_power_scaling", 1.0 );
    you.magic->learn_spell( spell_teleport_warper_combat, you, true );
    you.magic->get_spell( spell_teleport_warper_combat ).set_level( you, 10 );
    you.recalculate_enchantment_cache();
    REQUIRE( you.enchantment_cache->modify_melee_damage( damage_bash, 10.0 ) == Approx( 10.0 ) );

    you.add_effect( effect_teleport_warper_combat, 1_hours );
    you.recalculate_enchantment_cache();
    // ( 10 * 0.03 + 0.05 ) * scaling_factor( intelligence 8 ) * 1.0, so above zero
    for( const damage_type_id &dt : {
             damage_bash, damage_cut, damage_stab
         } ) {
        CAPTURE( dt.str() );
        CHECK( you.enchantment_cache->modify_melee_damage( dt, 10.0 ) > 10.0 );
    }
}

// MoM defined its Pyrokinetic Fog emitter under Magiclysm's Cloak of Warmth id,
// so loading MoM after Magiclysm replaced Cloak of Warmth with a nameless fog
// emitter.  The fog effect must keep its own id and leave Magiclysm's alone.
TEST_CASE( "mom_pyrokinetic_fog_effect_keeps_its_own_id", "[mindovermatter][psionics]" )
{
    if( !mom_loaded() ) {
        return; // Mind Over Matter is not loaded
    }
    REQUIRE( effect_nether_attunement_pyrokinetic_fog.is_valid() );
    CHECK( effect_nether_attunement_pyrokinetic_fog->get_remove_message() ==
           "The roiling fog surrounding you dissipates." );
    if( spell_kelvinist_anti_cold.is_valid() ) {
        REQUIRE( effect_kelvinist_anti_cold.is_valid() );
        CHECK( effect_kelvinist_anti_cold->get_remove_message() == "A cool breeze hits your skin." );
    } else {
        CHECK_FALSE( effect_kelvinist_anti_cold.is_valid() );
    }
}
