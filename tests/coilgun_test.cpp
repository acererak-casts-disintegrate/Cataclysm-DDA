#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character_attire.h"
#include "coordinates.h"
#include "damage.h"
#include "explosion.h"
#include "field_type.h"
#include "item.h"
#include "item_group.h"
#include "item_location.h"
#include "itype.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_helpers.h"
#include "material.h"
#include "monster.h"
#include "morale_types.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "ret_val.h"
#include "type_id.h"
#include "units.h"

static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cold( "cold" );

static const efftype_id effect_dazed( "dazed" );
static const efftype_id effect_onfire( "onfire" );

static const field_type_str_id field_fd_dazzling( "fd_dazzling" );

static const item_group_id item_group_NC_BLOOD_MAGE_SHRIKE_MERCHANT_misc(
    "NC_BLOOD_MAGE_SHRIKE_MERCHANT_misc" );
static const item_group_id item_group_ammo_milspec( "ammo_milspec" );
static const item_group_id item_group_arcana_purifying_shot_group(
    "arcana_purifying_shot_group" );
static const item_group_id item_group_cleansing_flame_casualties_basement(
    "cleansing_flame_casualties_basement" );
static const item_group_id item_group_enchanted_arrows( "enchanted_arrows" );
static const item_group_id item_group_energy_weapon_armory( "energy_weapon_armory" );
static const item_group_id item_group_kelvinist_items( "kelvinist_items" );
static const item_group_id item_group_nested_arcana_sanctified_scattercoiler_casualty(
    "nested_arcana_sanctified_scattercoiler_casualty" );
static const item_group_id item_group_sanguine_cult_casualties_fresh(
    "sanguine_cult_casualties_fresh" );
static const item_group_id item_group_technomancer_items( "technomancer_items" );

static const itype_id itype_3d_printer_advanced( "3d_printer_advanced" );
static const itype_id itype_UPS_off( "UPS_off" );
static const itype_id itype_afs_coil_canister_flechette( "afs_coil_canister_flechette" );
static const itype_id itype_afs_coil_canister_frag( "afs_coil_canister_frag" );
static const itype_id itype_afs_coil_canister_he( "afs_coil_canister_he" );
static const itype_id itype_afs_coil_canister_shot( "afs_coil_canister_shot" );
static const itype_id itype_afs_coil_canister_slug( "afs_coil_canister_slug" );
static const itype_id itype_afs_coil_dart_ap( "afs_coil_dart_ap" );
static const itype_id itype_afs_coil_dart_guided( "afs_coil_dart_guided" );
static const itype_id itype_afs_coil_dart_guided_factory( "afs_coil_dart_guided_factory" );
static const itype_id itype_afs_coil_dart_improvised( "afs_coil_dart_improvised" );
static const itype_id itype_afs_coil_dart_printed( "afs_coil_dart_printed" );
static const itype_id itype_afs_coil_dart_std( "afs_coil_dart_std" );
static const itype_id itype_afs_coil_feed_assist( "afs_coil_feed_assist" );
static const itype_id itype_afs_coil_heatsink( "afs_coil_heatsink" );
static const itype_id itype_afs_coil_liquid_loop( "afs_coil_liquid_loop" );
static const itype_id itype_afs_coil_optical_timing( "afs_coil_optical_timing" );
static const itype_id itype_afs_coil_overdrive( "afs_coil_overdrive" );
static const itype_id itype_afs_coil_phase_sleeve( "afs_coil_phase_sleeve" );
static const itype_id itype_afs_coil_power_selector( "afs_coil_power_selector" );
static const itype_id itype_afs_coil_power_selector_boost( "afs_coil_power_selector_boost" );
static const itype_id itype_afs_coil_pulse_shaper( "afs_coil_pulse_shaper" );
static const itype_id itype_afs_coil_regulator( "afs_coil_regulator" );
static const itype_id itype_afs_coil_spin_stabilizer( "afs_coil_spin_stabilizer" );
static const itype_id itype_afs_coilgun_lmg( "afs_coilgun_lmg" );
static const itype_id itype_afs_coilgun_machine_pistol( "afs_coilgun_machine_pistol" );
static const itype_id itype_afs_coilgun_marksman( "afs_coilgun_marksman" );
static const itype_id itype_afs_coilgun_pdw( "afs_coilgun_pdw" );
static const itype_id itype_afs_coilgun_pistol( "afs_coilgun_pistol" );
static const itype_id itype_afs_coilgun_turret( "afs_coilgun_turret" );
static const itype_id itype_afs_coilgun_underbarrel( "afs_coilgun_underbarrel" );
static const itype_id itype_afs_scattercoiler( "afs_scattercoiler" );
static const itype_id itype_afs_scattercoiler_auto( "afs_scattercoiler_auto" );
static const itype_id itype_afs_scattercoiler_drum( "afs_scattercoiler_drum" );
static const itype_id itype_afs_smart_coilgun_pdw( "afs_smart_coilgun_pdw" );
static const itype_id itype_afs_xm730_carbine( "afs_xm730_carbine" );
static const itype_id itype_afs_xm730_pistol( "afs_xm730_pistol" );
static const itype_id itype_afs_xm730s_whisper( "afs_xm730s_whisper" );
static const itype_id itype_arcana_bloodseeker_pdw( "arcana_bloodseeker_pdw" );
static const itype_id itype_arcana_sanctified_coiler_slug( "arcana_sanctified_coiler_slug" );
static const itype_id itype_blood_athame( "blood_athame" );
static const itype_id itype_coilgun( "coilgun" );
static const itype_id itype_combatnail( "combatnail" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_essence_blood( "essence_blood" );
static const itype_id itype_heavy_lathe_tool( "heavy_lathe_tool" );
static const itype_id itype_heavy_plus_battery_cell( "heavy_plus_battery_cell" );
static const itype_id itype_knee_mill_tool( "knee_mill_tool" );
static const itype_id itype_magiclysm_pyromantic_coiler_slug(
    "magiclysm_pyromantic_coiler_slug" );
static const itype_id itype_manual_shrike( "manual_shrike" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_nailmag( "nailmag" );
static const itype_id itype_reloaded_shot_00_arcana( "reloaded_shot_00_arcana" );
static const itype_id itype_shotcanister_bearing( "shotcanister_bearing" );
static const itype_id itype_steel_swarf( "steel_swarf" );
static const itype_id itype_swage( "swage" );

static const material_id material_steel( "steel" );

static const morale_type morale_arcana_bloodseeker( "morale_arcana_bloodseeker" );

static const recipe_id recipe_afs_coil_canister_frag( "afs_coil_canister_frag" );
static const recipe_id recipe_afs_coil_canister_frag_machined( "afs_coil_canister_frag_machined" );
static const recipe_id recipe_afs_coil_canister_frag_metal_printed(
    "afs_coil_canister_frag_metal_printed" );
static const recipe_id recipe_afs_coil_canister_frag_turned( "afs_coil_canister_frag_turned" );
static const recipe_id recipe_afs_coil_canister_he( "afs_coil_canister_he" );
static const recipe_id recipe_afs_coil_canister_he_machined( "afs_coil_canister_he_machined" );
static const recipe_id recipe_afs_coil_canister_he_metal_printed(
    "afs_coil_canister_he_metal_printed" );
static const recipe_id recipe_afs_coil_canister_he_turned( "afs_coil_canister_he_turned" );
static const recipe_id recipe_afs_coil_canister_slug( "afs_coil_canister_slug" );
static const recipe_id recipe_afs_coil_canister_slug_turned( "afs_coil_canister_slug_turned" );
static const recipe_id recipe_afs_coil_dart_improvised( "afs_coil_dart_improvised" );
static const recipe_id recipe_afs_coil_dart_improvised_turned( "afs_coil_dart_improvised_turned" );
static const recipe_id recipe_arcana_sanctified_coiler_slug( "arcana_sanctified_coiler_slug" );
static const recipe_id recipe_arcana_sanctified_coiler_slug_metal_printed(
    "arcana_sanctified_coiler_slug_metal_printed" );
static const recipe_id recipe_arcana_sanctified_coiler_slug_turned(
    "arcana_sanctified_coiler_slug_turned" );
static const recipe_id recipe_magiclysm_pyromantic_coiler_slug(
    "magiclysm_pyromantic_coiler_slug" );
static const recipe_id recipe_magiclysm_pyromantic_coiler_slug_machined(
    "magiclysm_pyromantic_coiler_slug_machined" );
static const recipe_id recipe_magiclysm_pyromantic_coiler_slug_metal_printed(
    "magiclysm_pyromantic_coiler_slug_metal_printed" );
static const recipe_id recipe_magiclysm_pyromantic_coiler_slug_turned(
    "magiclysm_pyromantic_coiler_slug_turned" );

static const skill_id skill_gun( "gun" );
static const skill_id skill_shotgun( "shotgun" );

static const spell_id
spell_arcana_sanctified_slug_consecrate( "arcana_sanctified_slug_consecrate" );

static const ter_str_id ter_t_floor_resin( "t_floor_resin" );
static const ter_str_id ter_t_rock_floor_no_roof( "t_rock_floor_no_roof" );

static const trait_id trait_DEBUG_NODMG( "DEBUG_NODMG" );
static const trait_id trait_PROF_SANGUINE( "PROF_SANGUINE" );
static const trait_id trait_PSYCHOPATH( "PSYCHOPATH" );

// Clear random mechanical malfunctions (1/768+ per shot on non-NEVER_JAMS coilguns) and
// accumulated heat so repeated firing tests don't flake on unrelated RNG jam rolls.
static void fire_reliable_shot( avatar &shooter, map &here, const tripoint_bub_ms &target,
                                item &gun )
{
    for( int attempt = 0; attempt < 10; ++attempt ) {
        gun.faults.clear();
        gun.set_var( "gun_heat", 0.0 );
        shooter.recoil = 0;
        if( shooter.fire_gun( here, target, 1, gun ) == 1 ) {
            return;
        }
    }
    FAIL( "Gun failed to fire after clearing faults and heat across 10 attempts" );
}

// Whether any alternative of any tool group of the recipe is the given tool
static bool recipe_uses_tool( const recipe_id &rec, const itype_id &tool )
{
    for( const std::vector<tool_comp> &group : rec->simple_requirements().get_tools() ) {
        for( const tool_comp &comp : group ) {
            if( comp.type == tool ) {
                return true;
            }
        }
    }
    return false;
}

// A lathe-turned recipe runs on the lathe, not the swage, and leaves steel swarf behind
static void check_turned( const recipe_id &rec )
{
    CAPTURE( rec.str() );
    REQUIRE( rec.is_valid() );
    CHECK( recipe_uses_tool( rec, itype_heavy_lathe_tool ) );
    CHECK_FALSE( recipe_uses_tool( rec, itype_swage ) );
    CHECK( rec->get_byproducts().count( itype_steel_swarf ) );
}

TEST_CASE( "core_coilgun_matches_design", "[gun][coilgun]" )
{
    const item gun( itype_coilgun );
    CHECK( gun.type->gun->rail_life == 0 );
    CHECK( gun.get_gun_energy_drain() == 2_kJ );
    CHECK( gun.gun_noise().volume == 9 );
    CHECK( gun.type->gun->recoil == 60 );
    CHECK( gun.gun_damage( itype_nail ).total_damage() == Approx( 4.0f ) );
    CHECK( gun.gun_damage( itype_combatnail ).total_damage() == Approx( 7.0f ) );
}

TEST_CASE( "aftershock_coilguns_match_their_design", "[gun][coilgun]" )
{
    if( !itype_afs_xm730_carbine.is_valid() ) {
        return; // Aftershock is not loaded
    }

    struct coilgun_design {
        itype_id gun;
        itype_id ammo;
        float damage;
        float pen;
        units::energy drain;
        int noise;
        int raw_recoil;
    };
    const std::vector<coilgun_design> designs = {
        { itype_afs_coilgun_pistol, itype_combatnail, 6, 3, 1_kJ, 7, 50 },
        { itype_afs_coilgun_machine_pistol, itype_combatnail, 6, 3, 1_kJ, 8, 50 },
        { itype_afs_coilgun_underbarrel, itype_combatnail, 6, 3, 1_kJ, 7, 50 },
        { itype_afs_coilgun_pdw, itype_combatnail, 9, 4, 2_kJ, 8, 80 },
        { itype_afs_smart_coilgun_pdw, itype_combatnail, 9, 4, 3_kJ, 8, 80 },
        { itype_afs_coilgun_lmg, itype_combatnail, 8, 3, 2_kJ, 9, 70 },
        { itype_afs_coilgun_turret, itype_combatnail, 11, 4, 3_kJ, 11, 100 },
        { itype_afs_coilgun_marksman, itype_combatnail, 22, 5, 10_kJ, 22, 240 },
        { itype_afs_scattercoiler, itype_afs_coil_canister_slug, 34, 3, 10_kJ, 10, 1350 },
        { itype_afs_scattercoiler, itype_afs_coil_canister_shot, 42, 1, 10_kJ, 10, 1650 },
        { itype_afs_scattercoiler, itype_afs_coil_canister_flechette, 38, 3, 10_kJ, 10, 1350 },
        { itype_afs_scattercoiler, itype_shotcanister_bearing, 21, 2, 10_kJ, 10, 950 },
        { itype_afs_scattercoiler_auto, itype_afs_coil_canister_slug, 34, 3, 10_kJ, 11, 1350 },
        { itype_afs_scattercoiler_auto, itype_afs_coil_canister_shot, 42, 1, 10_kJ, 11, 1650 },
        { itype_afs_xm730_pistol, itype_afs_coil_dart_std, 20, 4, 2_kJ, 3, 600 },
        { itype_afs_xm730_pistol, itype_afs_coil_dart_ap, 17, 10, 2_kJ, 3, 630 },
        { itype_afs_xm730_carbine, itype_afs_coil_dart_std, 28, 4, 3_kJ, 4, 600 },
        { itype_afs_xm730_carbine, itype_afs_coil_dart_ap, 25, 10, 3_kJ, 4, 630 },
        { itype_afs_xm730_carbine, itype_afs_coil_dart_improvised, 20, 2, 3_kJ, 4, 350 },
        { itype_afs_xm730s_whisper, itype_afs_coil_dart_guided_factory, 29, 6, 4_kJ, 4, 610 },
        { itype_afs_xm730s_whisper, itype_afs_coil_dart_guided, 22, 4, 4_kJ, 4, 400 },
    };

    for( const coilgun_design &design : designs ) {
        CAPTURE( design.gun.str(), design.ammo.str() );
        const item gun( design.gun );
        const damage_instance di = gun.gun_damage( design.ammo );
        REQUIRE( di.damage_units.size() == 1 );
        CHECK( di.total_damage() == Approx( design.damage ) );
        CHECK( di.damage_units.front().res_pen == Approx( design.pen ) );
        CHECK( gun.get_gun_energy_drain() == design.drain );
        CHECK( gun.gun_noise().volume == design.noise );
        const int raw_recoil = gun.type->gun->recoil + design.ammo->ammo->recoil;
        CHECK( raw_recoil == design.raw_recoil );
    }

    // Tungsten-cored factory 7x30mm darts are denser than plain-steel survivor darts
    CHECK( itype_afs_coil_dart_std->weight == 15_gram );
    CHECK( itype_afs_coil_dart_ap->weight == 16_gram );
    CHECK( itype_afs_coil_dart_guided_factory->weight == 16_gram );
    CHECK( itype_afs_coil_dart_improvised->weight == 9_gram );
    CHECK( itype_afs_coil_dart_guided->weight == 10_gram );
    if( itype_afs_coil_dart_printed.is_valid() ) {
        CHECK( itype_afs_coil_dart_printed->weight == 9_gram );
        const item carbine( itype_afs_xm730_carbine );
        CHECK( carbine.gun_damage( itype_afs_coil_dart_printed ).total_damage() == Approx( 22.0f ) );
        CHECK( itype_afs_coil_dart_printed->ammo->recoil == 360 );
    }
}

TEST_CASE( "aftershock_coilgun_mods_scale_proportionally_and_fit_core_coilgun",
           "[gun][gunmod][coilgun]" )
{
    if( !itype_afs_xm730_carbine.is_valid() ) {
        return; // Aftershock is not loaded
    }

    // Proportional capacitor mods scale damage across tiers without breaking low- or high-damage guns
    const std::vector<std::pair<itype_id, float>> cap_mods = {
        { itype_afs_coil_overdrive, 28.0f * 1.15f },
        { itype_afs_coil_regulator, 28.0f * 0.92f },
        { itype_afs_coil_pulse_shaper, 28.0f * 0.92f },
        { itype_afs_coil_power_selector, 28.0f * 0.85f },
        { itype_afs_coil_power_selector_boost, 28.0f * 1.10f },
    };
    for( const std::pair<itype_id, float> &entry : cap_mods ) {
        CAPTURE( entry.first.str() );
        item carbine( itype_afs_xm730_carbine );
        REQUIRE( carbine.put_in( item( entry.first ), pocket_type::MOD ).success() );
        CHECK( carbine.gun_damage( itype_afs_coil_dart_std ).total_damage() ==
               Approx( entry.second ) );
    }

    // Overdrive fits the scattercoiler and scales both point-blank and per-pellet shot damage by 1.15x
    item scatter( itype_afs_scattercoiler );
    scatter.ammo_set( itype_afs_coil_canister_shot, 4 );
    REQUIRE( scatter.gun_damage( true, false ).total_damage() == Approx( 42.0f ) );
    REQUIRE( scatter.gun_damage( true, true ).total_damage() == Approx( 11.0f ) );
    REQUIRE( scatter.put_in( item( itype_afs_coil_overdrive ), pocket_type::MOD ).success() );
    CHECK( scatter.gun_damage( true, false ).total_damage() == Approx( 42.0f * 1.15f ) );
    CHECK( scatter.gun_damage( true, true ).total_damage() == Approx( 11.0f * 1.15f ) );
    CHECK( scatter.get_gun_energy_drain() == 15_kJ );

    // Core coilgun accepts Aftershock's non-overheating makeshift coilgun mods, and optical timing
    // trims energy drain rather than increasing it
    item base( itype_coilgun );
    REQUIRE( base.put_in( item( itype_afs_coil_optical_timing ), pocket_type::MOD ).success() );
    CHECK( base.get_gun_energy_drain() == 1900_J );
    REQUIRE( base.put_in( item( itype_afs_coil_regulator ), pocket_type::MOD ).success() );
    REQUIRE( base.put_in( item( itype_afs_coil_spin_stabilizer ), pocket_type::MOD ).success() );
    REQUIRE( base.put_in( item( itype_afs_coil_feed_assist ), pocket_type::MOD ).success() );
}

TEST_CASE( "arcana_bloodseeker_pdw_matches_design", "[gun][coilgun][arcana]" )
{
    if( !itype_arcana_bloodseeker_pdw.is_valid() ) {
        return; // Arcana + Aftershock not both loaded
    }

    const item gun( itype_arcana_bloodseeker_pdw );
    CHECK( gun.get_gun_energy_drain() == 9_kJ );
    CHECK( gun.type->gun->range == 16 );
    CHECK( gun.type->gun->heat_per_shot == Approx( 1.5 ) );
    CHECK( gun.type->gun->cooling_value == Approx( 4.0 ) );
    CHECK( gun.gun_noise().volume == 8 );

    // Base nail + cold warmth-feeding rider (1 cold, AP 5)
    const damage_instance di = gun.gun_damage( itype_combatnail );
    REQUIRE( di.damage_units.size() == 2 );
    CHECK( di.type_damage( damage_bullet ) == Approx( 9.0f ) );
    CHECK( di.type_arpen( damage_bullet ) == Approx( 4.0f ) );
    CHECK( di.type_damage( damage_cold ) == Approx( 1.0f ) );
    CHECK( di.type_arpen( damage_cold ) == Approx( 5.0f ) );

    // Overdrive scales bullet damage without disturbing the 1 cold rider
    item modded( itype_arcana_bloodseeker_pdw );
    REQUIRE( modded.put_in( item( itype_afs_coil_overdrive ), pocket_type::MOD ).success() );
    const damage_instance modded_di = modded.gun_damage( itype_combatnail );
    CHECK( modded_di.type_damage( damage_bullet ) == Approx( 9.0f * 1.15f ) );
    CHECK( modded_di.type_damage( damage_cold ) == Approx( 1.0f ) );
    CHECK( modded_di.type_arpen( damage_cold ) == Approx( 5.0f ) );
    CHECK( modded.get_gun_energy_drain() == 13500_J );

    // All compatible Aftershock smart coilgun PDW mods fit
    const std::vector<itype_id> mods = {
        itype_afs_coil_overdrive,
        itype_afs_coil_regulator,
        itype_afs_coil_pulse_shaper,
        itype_afs_coil_power_selector,
        itype_afs_coil_power_selector_boost,
        itype_afs_coil_heatsink,
        itype_afs_coil_phase_sleeve,
        itype_afs_coil_liquid_loop,
        itype_afs_coil_feed_assist,
    };
    for( const itype_id &mod_id : mods ) {
        CAPTURE( mod_id.str() );
        item candidate( itype_arcana_bloodseeker_pdw );
        CHECK( candidate.put_in( item( mod_id ), pocket_type::MOD ).success() );
    }

    // Guidance enchantment when wielded: -90% dispersion (not stacked with base -50%),
    // +40% weakpoint accuracy, and full 1.0 friendly-fire avoidance
    auto equip_and_load = []( avatar & shooter ) {
        clear_map();
        clear_avatar();
        shooter.worn.wear_item( shooter, item( itype_debug_backpack ), false, false );
        item ups( itype_UPS_off );
        item cell( itype_heavy_plus_battery_cell );
        cell.ammo_set( cell.ammo_default() );
        REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
        shooter.i_add( ups );

        item bloodseeker( itype_arcana_bloodseeker_pdw );
        item mag( itype_nailmag );
        mag.ammo_set( itype_nail, 50 );
        REQUIRE( bloodseeker.put_in( mag, pocket_type::MAGAZINE_WELL ).success() );
        REQUIRE( shooter.wield( bloodseeker ) );
        shooter.recalculate_enchantment_cache();
    };

    map &here = get_map();
    avatar &shooter = get_avatar();
    equip_and_load( shooter );

    CHECK( shooter.enchantment_cache->modify_value(
               enchant_vals::mod::WEAPON_DISPERSION, 1.0 ) == Approx( 0.1 ) );
    CHECK( shooter.enchantment_cache->modify_value(
               enchant_vals::mod::WEAKPOINT_ACCURACY, 100.0 ) == Approx( 140.0 ) );
    CHECK( shooter.enchantment_cache->modify_value(
               enchant_vals::mod::AVOID_FRIENDRY_FIRE, 0.0 ) == Approx( 1.0 ) );

    // Firing stacks wrongness morale -1 per shot up to -25 for standard characters
    const tripoint_bub_ms target = shooter.pos_bub() + tripoint_rel_ms( 5, 0, 0 );
    item_location wielded = shooter.get_wielded_item();
    REQUIRE( wielded );
    fire_reliable_shot( shooter, here, target, *wielded );
    CHECK( shooter.has_morale( morale_arcana_bloodseeker ) == -1 );
    for( int i = 0; i < 30; ++i ) {
        fire_reliable_shot( shooter, here, target, *wielded );
    }
    CHECK( shooter.has_morale( morale_arcana_bloodseeker ) == -25 );

    // Sanguine-aligned and desensitized characters cap at -10 instead of -25
    for( const trait_id &trait : std::vector<trait_id> { trait_PROF_SANGUINE, trait_PSYCHOPATH } ) {
        CAPTURE( trait.str() );
        equip_and_load( shooter );
        shooter.toggle_trait( trait );
        wielded = shooter.get_wielded_item();
        REQUIRE( wielded );
        for( int i = 0; i < 15; ++i ) {
            fire_reliable_shot( shooter, here, target, *wielded );
        }
        CHECK( shooter.has_morale( morale_arcana_bloodseeker ) == -10 );
    }

    // Loot group extensions include Bloodseeker PDW while preserving base entries
    CHECK( item_group::group_contains_item(
               item_group_sanguine_cult_casualties_fresh, itype_arcana_bloodseeker_pdw ) );
    CHECK( item_group::group_contains_item(
               item_group_sanguine_cult_casualties_fresh, itype_blood_athame ) );
    CHECK( item_group::group_contains_item(
               item_group_NC_BLOOD_MAGE_SHRIKE_MERCHANT_misc, itype_arcana_bloodseeker_pdw ) );
    CHECK( item_group::group_contains_item(
               item_group_NC_BLOOD_MAGE_SHRIKE_MERCHANT_misc, itype_manual_shrike ) );
    CHECK( item_group::group_contains_item(
               item_group_NC_BLOOD_MAGE_SHRIKE_MERCHANT_misc, itype_essence_blood ) );
}

TEST_CASE( "arcana_sanctified_coiler_slug_matches_design", "[gun][coilgun][arcana]" )
{
    if( !itype_arcana_sanctified_coiler_slug.is_valid() ) {
        // Multi-mod interaction folder aftershock,3d_printing must not load without all required mods
        CHECK_FALSE( recipe_arcana_sanctified_coiler_slug.is_valid() );
        CHECK_FALSE( recipe_arcana_sanctified_coiler_slug_metal_printed.is_valid() );
        CHECK_FALSE( recipe_arcana_sanctified_coiler_slug_turned.is_valid() );
        return;
    }

    // Ferromagnetic base material (steel > silver) so scattercoilers accept it, non-recoverable
    const item slug( itype_arcana_sanctified_coiler_slug );
    CHECK( slug.get_base_material().id == material_steel );
    // Scattercoiler canister recoil follows mass at 8 per gram: 60 g
    CHECK( slug.type->ammo->recoil == 480 );
    CHECK( slug.type->ammo->recovery_chance == 0 );
    CHECK( slug.type->ammo->range == 12 );

    item scatter( itype_afs_scattercoiler );
    CHECK( scatter.put_in( item( itype_arcana_sanctified_coiler_slug, calendar::turn, 4 ),
                           pocket_type::MAGAZINE ).success() );
    CHECK( scatter.ammo_remaining() == 4 );
    // Damage follows the square root of mass: 25 for a 50 g solid slug, so 27 at 60 g, plus 9
    const damage_instance di = scatter.gun_damage( itype_arcana_sanctified_coiler_slug );
    CHECK( di.type_damage( damage_bullet ) == Approx( 36.0f ) );
    CHECK( di.type_arpen( damage_bullet ) == Approx( 3.0f ) );

    item drum( itype_afs_scattercoiler_drum );
    CHECK( drum.put_in( item( itype_arcana_sanctified_coiler_slug, calendar::turn, 12 ),
                        pocket_type::MAGAZINE ).success() );
    CHECK( drum.ammo_remaining() == 12 );

    // Base recipe is always present with Arcana + Aftershock; 3D-printed-core recipe loads
    // strictly when 3D Printing is also active via mod_interactions/aftershock,3d_printing/
    CHECK( recipe_arcana_sanctified_coiler_slug.is_valid() );
    CHECK( recipe_arcana_sanctified_coiler_slug_metal_printed.is_valid() ==
           itype_3d_printer_advanced.is_valid() );
    // The lathe-turned core still needs the crucible for the silver jacket
    check_turned( recipe_arcana_sanctified_coiler_slug_turned );

    auto equip_scattercoiler = []( avatar & shooter ) {
        clear_map();
        clear_avatar();
        shooter.set_dex_bonus( 12 );
        shooter.set_per_bonus( 12 );
        shooter.set_skill_level( skill_gun, 10 );
        shooter.set_skill_level( skill_shotgun, 10 );
        shooter.worn.wear_item( shooter, item( itype_debug_backpack ), false, false );
        item ups( itype_UPS_off );
        item cell( itype_heavy_plus_battery_cell );
        cell.ammo_set( cell.ammo_default() );
        REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
        shooter.i_add( ups );

        item gun( itype_afs_scattercoiler );
        gun.ammo_set( itype_arcana_sanctified_coiler_slug, 4 );
        REQUIRE( shooter.wield( gun ) );
        shooter.recoil = 0;
    };

    map &here = get_map();
    avatar &shooter = get_avatar();

    // Live firing test: AoE 1 terrain consecration, AoE 0 intruder pure damage + daze,
    // ARCANA_DAZZLE_SHOT field on impact tile, and zero slug recovery
    equip_scattercoiler( shooter );
    const tripoint_bub_ms target = shooter.pos_bub() + tripoint_rel_ms( 2, 0, 0 );
    for( int dx = -2; dx <= 2; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            here.ter_set( target + tripoint_rel_ms( dx, dy, 0 ), ter_t_floor_resin );
        }
    }
    monster &nether_hit = spawn_test_monster( "mon_shoggoth", target );
    monster &nether_adj = spawn_test_monster( "mon_shoggoth", target + tripoint_rel_ms( 0, 1, 0 ) );
    const int nether_hp_before = nether_hit.get_hp();
    const int adj_hp_before = nether_adj.get_hp();

    item_location wielded = shooter.get_wielded_item();
    REQUIRE( wielded );
    fire_reliable_shot( shooter, here, target, *wielded );

    CHECK( nether_hp_before - nether_hit.get_hp() >= 35 );
    CHECK( nether_hit.has_effect( effect_dazed ) );
    CHECK( nether_adj.get_hp() == adj_hp_before );
    CHECK_FALSE( nether_adj.has_effect( effect_dazed ) );
    CHECK( here.get_field_intensity( target, field_fd_dazzling ) == 3 );
    for( const item &ground_item : here.i_at( target ) ) {
        CHECK( ground_item.typeId() != itype_arcana_sanctified_coiler_slug );
    }
    for( int dx = -2; dx <= 2; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            const tripoint_bub_ms p = target + tripoint_rel_ms( dx, dy, 0 );
            if( std::max( std::abs( dx ), std::abs( dy ) ) <= 1 ) {
                CHECK( here.ter( p ) == ter_t_rock_floor_no_roof );
            } else {
                CHECK( here.ter( p ) == ter_t_floor_resin );
            }
        }
    }

    // Live firing test against mundane target: bullet damage + dazzle field, no daze
    equip_scattercoiler( shooter );
    const tripoint_bub_ms hulk_pos = shooter.pos_bub() + tripoint_rel_ms( 2, 0, 0 );
    monster &hulk = spawn_test_monster( "mon_zombie_hulk", hulk_pos );
    const int hulk_hp_before = hulk.get_hp();
    wielded = shooter.get_wielded_item();
    REQUIRE( wielded );
    fire_reliable_shot( shooter, here, hulk_pos, *wielded );
    CHECK( hulk.get_hp() < hulk_hp_before );
    CHECK_FALSE( hulk.has_effect( effect_dazed ) );
    CHECK( here.get_field_intensity( hulk_pos, field_fd_dazzling ) == 3 );

    // Direct spell bounds check: intruders take 35-45 pure + daze, summons take 75-85 pure + daze,
    // mundane zombies take 0 spell damage and are not dazed
    clear_map();
    clear_avatar();
    const tripoint_bub_ms spell_pt = shooter.pos_bub() + tripoint_rel_ms( 3, 0, 0 );
    const spell consecrate_spell( spell_arcana_sanctified_slug_consecrate );

    monster &spell_nether = spawn_test_monster( "mon_shoggoth", spell_pt );
    const int sn_before = spell_nether.get_hp();
    consecrate_spell.cast_all_effects( shooter, spell_pt );
    const int sn_dmg = sn_before - spell_nether.get_hp();
    CHECK( sn_dmg >= 35 );
    CHECK( sn_dmg <= 45 );
    CHECK( spell_nether.has_effect( effect_dazed ) );

    clear_map();
    monster &spell_summon = spawn_test_monster( "mon_shoggoth_summoned", spell_pt );
    const int ss_before = spell_summon.get_hp();
    consecrate_spell.cast_all_effects( shooter, spell_pt );
    const int ss_dmg = ss_before - spell_summon.get_hp();
    CHECK( ss_dmg >= 75 );
    CHECK( ss_dmg <= 85 );
    CHECK( spell_summon.has_effect( effect_dazed ) );

    clear_map();
    monster &spell_hulk = spawn_test_monster( "mon_zombie_hulk", spell_pt );
    const int sh_before = spell_hulk.get_hp();
    consecrate_spell.cast_all_effects( shooter, spell_pt );
    CHECK( spell_hulk.get_hp() == sh_before );
    CHECK_FALSE( spell_hulk.has_effect( effect_dazed ) );

    // Post-Cataclysm Cleansing Flame loot groups: ammo merchant stock + loaded casualty guns
    CHECK( item_group::group_contains_item(
               item_group_arcana_purifying_shot_group, itype_arcana_sanctified_coiler_slug ) );
    CHECK( item_group::group_contains_item(
               item_group_arcana_purifying_shot_group, itype_reloaded_shot_00_arcana ) );
    CHECK( item_group::group_contains_item(
               item_group_cleansing_flame_casualties_basement, itype_afs_scattercoiler ) );
    CHECK( item_group::group_contains_item(
               item_group_cleansing_flame_casualties_basement, itype_afs_scattercoiler_auto ) );

    bool saw_scattercoiler = false;
    bool saw_auto_scattercoiler = false;
    for( int i = 0; i < 60 && ( !saw_scattercoiler || !saw_auto_scattercoiler ); ++i ) {
        const item_group::ItemList spawned = item_group::items_from(
                item_group_nested_arcana_sanctified_scattercoiler_casualty );
        REQUIRE( spawned.size() == 1 );
        const item &gun = spawned.front();
        CHECK( gun.ammo_current() == itype_arcana_sanctified_coiler_slug );
        if( gun.typeId() == itype_afs_scattercoiler ) {
            saw_scattercoiler = true;
            CHECK( gun.ammo_remaining() >= 1 );
            CHECK( gun.ammo_remaining() <= 4 );
        } else if( gun.typeId() == itype_afs_scattercoiler_auto ) {
            saw_auto_scattercoiler = true;
            REQUIRE( gun.magazine_current() != nullptr );
            CHECK( gun.magazine_current()->typeId() == itype_afs_scattercoiler_drum );
            CHECK( gun.ammo_remaining() >= 3 );
            CHECK( gun.ammo_remaining() <= 10 );
        } else {
            FAIL( "Unexpected casualty scattercoiler item: " << gun.typeId().str() );
        }
    }
    CHECK( saw_scattercoiler );
    CHECK( saw_auto_scattercoiler );
}

TEST_CASE( "aftershock_hollow_coiler_slugs_match_design", "[gun][coilgun][aftershock]" )
{
    if( !itype_afs_coil_canister_he.is_valid() ) {
        CHECK_FALSE( itype_afs_coil_canister_frag.is_valid() );
        CHECK_FALSE( recipe_afs_coil_canister_he.is_valid() );
        CHECK_FALSE( recipe_afs_coil_canister_he_machined.is_valid() );
        CHECK_FALSE( recipe_afs_coil_canister_he_metal_printed.is_valid() );
        CHECK_FALSE( recipe_afs_coil_canister_frag.is_valid() );
        CHECK_FALSE( recipe_afs_coil_canister_frag_machined.is_valid() );
        CHECK_FALSE( recipe_afs_coil_canister_frag_metal_printed.is_valid() );
        CHECK_FALSE( recipe_afs_coil_canister_he_turned.is_valid() );
        CHECK_FALSE( recipe_afs_coil_canister_frag_turned.is_valid() );
        return;
    }

    // Both hollow slugs stay ferromagnetic (steel base material), non-recoverable, and fit
    // both the internal scattercoiler magazine and the 12-round drum
    for( const itype_id &slug_id : std::vector<itype_id> {
    itype_afs_coil_canister_he, itype_afs_coil_canister_frag
} ) {
        CAPTURE( slug_id.str() );
        const item slug( slug_id );
        CHECK( slug.get_base_material().id == material_steel );
        // Scattercoiler canister recoil follows mass at 8 per gram: 36 g, rounded to the nearest 10
        CHECK( slug.type->ammo->recoil == 290 );
        CHECK( slug.type->ammo->recovery_chance == 0 );
        CHECK( slug.type->ammo->range == 12 );

        item scatter( itype_afs_scattercoiler );
        CHECK( scatter.put_in( item( slug_id, calendar::turn, 4 ),
                               pocket_type::MAGAZINE ).success() );
        const damage_instance di = scatter.gun_damage( slug_id );
        CHECK( di.type_damage( damage_bullet ) == Approx( 20.0f ) );
        CHECK( di.type_arpen( damage_bullet ) == Approx( 0.0f ) );

        item drum( itype_afs_scattercoiler_drum );
        CHECK( drum.put_in( item( slug_id, calendar::turn, 12 ),
                            pocket_type::MAGAZINE ).success() );
    }

    // Forged-from-scratch and machined-from-solid-slug recipes always load with Aftershock,
    // while the 3D-printed metal shell recipes exist strictly when 3D Printing is also active
    CHECK( recipe_afs_coil_canister_he.is_valid() );
    CHECK( recipe_afs_coil_canister_he_machined.is_valid() );
    CHECK( recipe_afs_coil_canister_frag.is_valid() );
    CHECK( recipe_afs_coil_canister_frag_machined.is_valid() );
    CHECK( recipe_afs_coil_canister_he_metal_printed.is_valid() ==
           itype_3d_printer_advanced.is_valid() );
    CHECK( recipe_afs_coil_canister_frag_metal_printed.is_valid() ==
           itype_3d_printer_advanced.is_valid() );
    // Lathe-turned versions always load with Aftershock; the fragmentation shell's
    // longitudinal score lines need a mill as well
    check_turned( recipe_afs_coil_canister_he_turned );
    check_turned( recipe_afs_coil_canister_frag_turned );
    CHECK( recipe_uses_tool( recipe_afs_coil_canister_frag_turned, itype_knee_mill_tool ) );
    CHECK_FALSE( recipe_uses_tool( recipe_afs_coil_canister_he_turned, itype_knee_mill_tool ) );

    // Rare military loot spawns
    CHECK( item_group::group_contains_item( item_group_ammo_milspec, itype_afs_coil_canister_he ) );
    CHECK( item_group::group_contains_item( item_group_ammo_milspec, itype_afs_coil_canister_frag ) );
    CHECK( item_group::group_contains_item(
               item_group_energy_weapon_armory, itype_afs_coil_canister_he ) );
    CHECK( item_group::group_contains_item(
               item_group_energy_weapon_armory, itype_afs_coil_canister_frag ) );

    auto equip_with_slug = []( avatar & shooter, const itype_id & ammo_id ) {
        clear_map();
        clear_avatar();
        shooter.toggle_trait( trait_DEBUG_NODMG );
        shooter.set_dex_bonus( 12 );
        shooter.set_per_bonus( 12 );
        shooter.set_skill_level( skill_gun, 10 );
        shooter.set_skill_level( skill_shotgun, 10 );
        shooter.worn.wear_item( shooter, item( itype_debug_backpack ), false, false );
        item ups( itype_UPS_off );
        item cell( itype_heavy_plus_battery_cell );
        cell.ammo_set( cell.ammo_default() );
        REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
        shooter.i_add( ups );

        item gun( itype_afs_scattercoiler );
        gun.ammo_set( ammo_id, 4 );
        REQUIRE( shooter.wield( gun ) );
        shooter.recoil = 0;
    };

    map &here = get_map();
    avatar &shooter = get_avatar();

    // HE slug: its unscored shell breaks into a few dozen heavy splinters that keep their force
    // through armour.  One slug takes at least an armoured zombie's normal health (bullet 51,
    // bash 64), while the frag slug's small splinters do less to the same armour.  Neighbours
    // are not checked: so few splinters leave the struck tile that one may be missed entirely.
    // Targets get high HP so on-kill mod EOCs are not triggered.
    constexpr int armoured_hp = 100000;
    equip_with_slug( shooter, itype_afs_coil_canister_he );
    const tripoint_bub_ms he_target = shooter.pos_bub() + tripoint_rel_ms( 2, 0, 0 );
    monster &he_hit = spawn_test_monster( "mon_zombie_armored", he_target );
    he_hit.set_hp( armoured_hp );

    item_location wielded = shooter.get_wielded_item();
    REQUIRE( wielded );
    fire_reliable_shot( shooter, here, he_target, *wielded );
    explosion_handler::process_explosions();

    const int he_armoured_damage = armoured_hp - he_hit.get_hp();
    CHECK( he_armoured_damage >= 120 );
    for( const item &ground_item : here.i_at( he_target ) ) {
        CHECK( ground_item.typeId() != itype_afs_coil_canister_he );
    }

    equip_with_slug( shooter, itype_afs_coil_canister_frag );
    const tripoint_bub_ms armoured_target = shooter.pos_bub() + tripoint_rel_ms( 2, 0, 0 );
    monster &frag_armoured = spawn_test_monster( "mon_zombie_armored", armoured_target );
    frag_armoured.set_hp( armoured_hp );
    wielded = shooter.get_wielded_item();
    REQUIRE( wielded );
    fire_reliable_shot( shooter, here, armoured_target, *wielded );
    explosion_handler::process_explosions();
    CHECK( armoured_hp - frag_armoured.get_hp() < he_armoured_damage );

    // Fragmentation slug: blast + shrapnel hits struck and adjacent targets and throws splinters
    // past the 2-tile blast radius to radius 3.  Use medium-sized targets so an MS_HUGE target at
    // ground zero doesn't occlude 100% of shrapnel, fire all 4 tube rounds across a 14-target
    // unshadowed radius-3 ring for RNG determinism, and keep targets alive so on-kill mod EOCs
    // (e.g. Bombastic Perks perk menu popups) are not triggered in automated tests.
    equip_with_slug( shooter, itype_afs_coil_canister_frag );
    const tripoint_bub_ms frag_target = shooter.pos_bub() + tripoint_rel_ms( 2, 0, 0 );
    monster &frag_hit = spawn_test_monster( "mon_zombie", frag_target );
    monster &frag_adj = spawn_test_monster( "mon_zombie",
                                            frag_target + tripoint_rel_ms( 0, 1, 0 ) );
    constexpr int frag_center_hp = 50000;
    constexpr int frag_outer_hp = 10000;
    frag_hit.set_hp( frag_center_hp );
    frag_adj.set_hp( frag_outer_hp );
    std::vector<monster *> frag_ring;
    for( const tripoint_rel_ms &offset : std::vector<tripoint_rel_ms> {
    { 3, 0, 0 }, { 3, 1, 0 }, { 3, -1, 0 },
    { 2, 2, 0 }, { 2, -2, 0 },
    { 1, 3, 0 }, { 1, -3, 0 }, { 0, -3, 0 },
    { -1, 3, 0 }, { -1, -3, 0 },
    { -2, 2, 0 }, { -2, -2, 0 },
    { -3, 1, 0 }, { -3, -1, 0 }
} ) {
        monster &ring_z = spawn_test_monster( "mon_zombie", frag_target + offset );
        ring_z.set_hp( frag_outer_hp );
        frag_ring.push_back( &ring_z );
    }

    wielded = shooter.get_wielded_item();
    REQUIRE( wielded );
    for( int shot = 0; shot < 4; ++shot ) {
        fire_reliable_shot( shooter, here, frag_target, *wielded );
        explosion_handler::process_explosions();
    }

    CHECK( frag_hit.get_hp() < frag_center_hp );
    CHECK( frag_adj.get_hp() < frag_outer_hp );
    int ring_damaged = 0;
    for( const monster *m : frag_ring ) {
        if( m->get_hp() < frag_outer_hp ) {
            ++ring_damaged;
        }
    }
    CHECK( ring_damaged > 0 );
    for( const item &ground_item : here.i_at( frag_target ) ) {
        CHECK( ground_item.typeId() != itype_afs_coil_canister_frag );
    }
}

TEST_CASE( "magiclysm_pyromantic_coiler_slug_matches_design", "[gun][coilgun][magiclysm]" )
{
    if( !itype_magiclysm_pyromantic_coiler_slug.is_valid() ) {
        // Both aftershock and multi-mod aftershock,3d_printing recipes must stay unloaded
        CHECK_FALSE( recipe_magiclysm_pyromantic_coiler_slug.is_valid() );
        CHECK_FALSE( recipe_magiclysm_pyromantic_coiler_slug_machined.is_valid() );
        CHECK_FALSE( recipe_magiclysm_pyromantic_coiler_slug_metal_printed.is_valid() );
        CHECK_FALSE( recipe_magiclysm_pyromantic_coiler_slug_turned.is_valid() );
        return;
    }

    const item slug( itype_magiclysm_pyromantic_coiler_slug );
    CHECK( slug.get_base_material().id == material_steel );
    // Scattercoiler canister recoil follows mass at 8 per gram: 52 g, rounded to the nearest 10
    CHECK( slug.type->ammo->recoil == 420 );
    CHECK( slug.type->ammo->recovery_chance == 0 );
    CHECK( slug.type->ammo->range == 12 );

    item scatter( itype_afs_scattercoiler );
    CHECK( scatter.put_in( item( itype_magiclysm_pyromantic_coiler_slug, calendar::turn, 4 ),
                           pocket_type::MAGAZINE ).success() );
    // Damage follows the square root of mass: 11 for the 36 g high-explosive slug, so 13 at 52 g, plus 9
    CHECK( scatter.gun_damage( itype_magiclysm_pyromantic_coiler_slug ).type_damage(
               damage_bullet ) == Approx( 22.0f ) );
    item drum( itype_afs_scattercoiler_drum );
    CHECK( drum.put_in( item( itype_magiclysm_pyromantic_coiler_slug, calendar::turn, 12 ),
                        pocket_type::MAGAZINE ).success() );

    // Forged-from-scratch and machined-from-solid-slug recipes load whenever Magiclysm +
    // Aftershock are active, while the 3D-printed recipe loads strictly with 3D Printing too
    CHECK( recipe_magiclysm_pyromantic_coiler_slug.is_valid() );
    CHECK( recipe_magiclysm_pyromantic_coiler_slug_machined.is_valid() );
    CHECK( recipe_magiclysm_pyromantic_coiler_slug_metal_printed.is_valid() ==
           itype_3d_printer_advanced.is_valid() );
    check_turned( recipe_magiclysm_pyromantic_coiler_slug_turned );

    // Rare Magiclysm loot spawns
    CHECK( item_group::group_contains_item(
               item_group_enchanted_arrows, itype_magiclysm_pyromantic_coiler_slug ) );
    CHECK( item_group::group_contains_item(
               item_group_technomancer_items, itype_magiclysm_pyromantic_coiler_slug ) );
    CHECK( item_group::group_contains_item(
               item_group_kelvinist_items, itype_magiclysm_pyromantic_coiler_slug ) );

    // Live firing test: ignites struck target, deals AoE-1 heat + fiery blast, leaves roaring fire
    clear_map();
    clear_avatar();
    map &here = get_map();
    avatar &shooter = get_avatar();
    shooter.toggle_trait( trait_DEBUG_NODMG );
    shooter.set_dex_bonus( 12 );
    shooter.set_per_bonus( 12 );
    shooter.set_skill_level( skill_gun, 10 );
    shooter.set_skill_level( skill_shotgun, 10 );
    shooter.worn.wear_item( shooter, item( itype_debug_backpack ), false, false );
    item ups( itype_UPS_off );
    item cell( itype_heavy_plus_battery_cell );
    cell.ammo_set( cell.ammo_default() );
    REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    shooter.i_add( ups );

    item gun( itype_afs_scattercoiler );
    gun.ammo_set( itype_magiclysm_pyromantic_coiler_slug, 4 );
    REQUIRE( shooter.wield( gun ) );
    shooter.recoil = 0;

    const tripoint_bub_ms target = shooter.pos_bub() + tripoint_rel_ms( 2, 0, 0 );
    monster &hit = spawn_test_monster( "mon_zombie_hulk", target );
    monster &adj = spawn_test_monster( "mon_zombie_hulk", target + tripoint_rel_ms( 0, 1, 0 ) );
    monster &far = spawn_test_monster( "mon_zombie_hulk", target + tripoint_rel_ms( 3, 0, 0 ) );
    const int hit_before = hit.get_hp();
    const int adj_before = adj.get_hp();
    const int far_before = far.get_hp();

    item_location wielded = shooter.get_wielded_item();
    REQUIRE( wielded );
    fire_reliable_shot( shooter, here, target, *wielded );
    explosion_handler::process_explosions();

    CHECK( hit_before - hit.get_hp() >= 40 );
    CHECK( hit.has_effect( effect_onfire ) );
    CHECK( adj_before - adj.get_hp() >= 30 );
    CHECK( far.get_hp() == far_before );

    bool saw_strong_fire = false;
    for( int dx = -1; dx <= 1; ++dx ) {
        for( int dy = -1; dy <= 1; ++dy ) {
            if( here.get_field_intensity( target + tripoint_rel_ms( dx, dy, 0 ), fd_fire ) >= 2 ) {
                saw_strong_fire = true;
            }
        }
    }
    CHECK( saw_strong_fire );
    for( const item &ground_item : here.i_at( target ) ) {
        CHECK( ground_item.typeId() != itype_magiclysm_pyromantic_coiler_slug );
    }
}

TEST_CASE( "aftershock_solid_slugs_and_darts_can_be_turned", "[gun][coilgun][aftershock]" )
{
    if( !itype_afs_scattercoiler.is_valid() ) {
        CHECK_FALSE( recipe_afs_coil_canister_slug_turned.is_valid() );
        CHECK_FALSE( recipe_afs_coil_dart_improvised_turned.is_valid() );
        return;
    }
    // The forged recipes stay on the forge and swage; the turned ones replace both with a lathe
    for( const recipe_id &forged : std::vector<recipe_id> {
    recipe_afs_coil_canister_slug, recipe_afs_coil_dart_improvised
} ) {
        CAPTURE( forged.str() );
        CHECK( recipe_uses_tool( forged, itype_swage ) );
        CHECK_FALSE( recipe_uses_tool( forged, itype_heavy_lathe_tool ) );
    }
    check_turned( recipe_afs_coil_canister_slug_turned );
    check_turned( recipe_afs_coil_dart_improvised_turned );
    CHECK( recipe_afs_coil_canister_slug_turned->makes_amount() == 10 );
    CHECK( recipe_afs_coil_dart_improvised_turned->makes_amount() == 20 );
}
