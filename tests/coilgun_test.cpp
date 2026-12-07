#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "damage.h"
#include "item.h"
#include "itype.h"
#include "pocket_type.h"
#include "ret_val.h"
#include "type_id.h"
#include "units.h"

static const itype_id itype_afs_coil_canister_flechette( "afs_coil_canister_flechette" );
static const itype_id itype_afs_coil_canister_shot( "afs_coil_canister_shot" );
static const itype_id itype_afs_coil_canister_slug( "afs_coil_canister_slug" );
static const itype_id itype_afs_coil_dart_ap( "afs_coil_dart_ap" );
static const itype_id itype_afs_coil_dart_guided( "afs_coil_dart_guided" );
static const itype_id itype_afs_coil_dart_guided_factory( "afs_coil_dart_guided_factory" );
static const itype_id itype_afs_coil_dart_improvised( "afs_coil_dart_improvised" );
static const itype_id itype_afs_coil_dart_printed( "afs_coil_dart_printed" );
static const itype_id itype_afs_coil_dart_std( "afs_coil_dart_std" );
static const itype_id itype_afs_coil_feed_assist( "afs_coil_feed_assist" );
static const itype_id itype_afs_coil_optical_timing( "afs_coil_optical_timing" );
static const itype_id itype_afs_coil_overdrive( "afs_coil_overdrive" );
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
static const itype_id itype_afs_smart_coilgun_pdw( "afs_smart_coilgun_pdw" );
static const itype_id itype_afs_xm730_carbine( "afs_xm730_carbine" );
static const itype_id itype_afs_xm730_pistol( "afs_xm730_pistol" );
static const itype_id itype_afs_xm730s_whisper( "afs_xm730s_whisper" );
static const itype_id itype_coilgun( "coilgun" );
static const itype_id itype_combatnail( "combatnail" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_shotcanister_bearing( "shotcanister_bearing" );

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
