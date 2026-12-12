#include <memory>
#include <string>
#include <vector>

#include "avatar.h"
#include "bionics.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "item.h"
#include "itype.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_helpers.h"
#include "monster.h"
#include "player_helpers.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "type_id.h"
#include "units.h"

// Aftershock's monofilament whip family and Arcana's refits of it.
// Every test returns early when the mod that defines its content is not loaded.

static const bionic_id bio_power_storage( "bio_power_storage" );

static const json_character_flag json_flag_BIONIC_WEAPON( "BIONIC_WEAPON" );

static const bionic_id bionic_afs_bio_monowhip( "afs_bio_monowhip" );
static const bionic_id bionic_afs_bio_monowhip_shock( "afs_bio_monowhip_shock" );
static const bionic_id bionic_afs_bio_monowhip_shock_emp( "afs_bio_monowhip_shock_emp" );
static const bionic_id bionic_afs_bio_monowhip_snare( "afs_bio_monowhip_snare" );
static const bionic_id bionic_afs_bio_monowhip_thermal( "afs_bio_monowhip_thermal" );

static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_heat( "heat" );

static const efftype_id effect_afs_monowhip_emp_recharge( "afs_monowhip_emp_recharge" );

static const itype_id itype_afs_bio_monowhip( "afs_bio_monowhip" );
static const itype_id itype_afs_bio_monowhip_cf( "afs_bio_monowhip_cf" );
static const itype_id itype_afs_bio_monowhip_keeper( "afs_bio_monowhip_keeper" );
static const itype_id itype_afs_bio_monowhip_sanguine( "afs_bio_monowhip_sanguine" );

static const mtype_id mon_tankbot( "mon_tankbot" );
static const mtype_id mon_zombie( "mon_zombie" );

static const recipe_id recipe_afs_bio_monowhip_cf( "afs_bio_monowhip_cf" );
static const recipe_id recipe_afs_bio_monowhip_keeper( "afs_bio_monowhip_keeper" );
static const recipe_id recipe_afs_bio_monowhip_sanguine( "afs_bio_monowhip_sanguine" );

static const spell_id spell_afs_monowhip_emp_discharge( "afs_monowhip_emp_discharge" );

static bionic &install( Character &you, const bionic_id &bid )
{
    you.add_bionic( bid );
    for( bionic &bio : *you.my_bionics ) {
        if( bio.id == bid ) {
            return bio;
        }
    }
    FAIL( "bionic " << bid.str() << " was not installed" );
    return you.bionic_at_index( 0 );
}

static void charge_up( Character &you )
{
    for( int i = 0; i < 4; ++i ) {
        you.add_bionic( bio_power_storage );
    }
    you.set_power_level( you.get_max_power_level() );
}

TEST_CASE( "monofilament_whips_install_together_and_swap_when_extended", "[bionics][monowhip]" )
{
    if( !bionic_afs_bio_monowhip_shock.is_valid() ) {
        return;
    }
    clear_avatar();
    avatar &you = get_avatar();
    charge_up( you );

    const std::vector<bionic_id> whips = { bionic_afs_bio_monowhip, bionic_afs_bio_monowhip_shock,
                                           bionic_afs_bio_monowhip_thermal, bionic_afs_bio_monowhip_snare
                                         };
    for( const bionic_id &whip : whips ) {
        install( you, whip );
    }
    for( const bionic_id &whip : whips ) {
        CHECK( you.has_bionic( whip ) );
        // None of them upgrades or blocks another
        CHECK_FALSE( whip->upgraded_bionic );
        CHECK( whip->available_upgrades.empty() );
    }
    // The shock whip's inductive mode comes with it
    CHECK( you.has_bionic( bionic_afs_bio_monowhip_shock_emp ) );

    for( const bionic_id &whip : whips ) {
        bionic *bio = nullptr;
        for( bionic &b : *you.my_bionics ) {
            if( b.id == whip ) {
                bio = &b;
            }
        }
        REQUIRE( bio != nullptr );
        REQUIRE( you.activate_bionic( *bio ) );
        CAPTURE( whip.str() );
        CHECK( you.get_wielded_item()->typeId() == whip->fake_weapon );
        CHECK( you.get_weapon_bionic_uid() == bio->get_uid() );
        int extended = 0;
        for( const bionic &b : *you.my_bionics ) {
            if( b.powered && b.info().has_flag( json_flag_BIONIC_WEAPON ) ) {
                ++extended;
            }
        }
        CHECK( extended == 1 );
    }
}

TEST_CASE( "extended_whips_charge_their_running_cost", "[bionics][monowhip]" )
{
    if( !bionic_afs_bio_monowhip_thermal.is_valid() ) {
        return;
    }
    clear_avatar();
    avatar &you = get_avatar();
    charge_up( you );
    bionic &thermal = install( you, bionic_afs_bio_monowhip_thermal );
    REQUIRE( thermal.info().charge_time == 1_seconds );
    REQUIRE( thermal.info().power_over_time == 300_J );

    REQUIRE( you.activate_bionic( thermal ) );
    const units::energy start = you.get_power_level();
    for( int turn = 0; turn < 10; ++turn ) {
        you.process_bionic( thermal );
    }
    CHECK( start - you.get_power_level() == 3_kJ );
}

TEST_CASE( "whip_modes_change_their_damage_bonuses", "[bionics][monowhip]" )
{
    if( !bionic_afs_bio_monowhip_shock.is_valid() ) {
        return;
    }
    clear_avatar();
    avatar &you = get_avatar();
    charge_up( you );

    GIVEN( "a superheated whip extended" ) {
        bionic &thermal = install( you, bionic_afs_bio_monowhip_thermal );
        REQUIRE( you.activate_bionic( thermal ) );
        you.recalculate_enchantment_cache();
        CHECK( you.enchantment_cache->modify_melee_damage( damage_heat, 0 ) == Approx( 12 ) );
        CHECK( you.enchantment_cache->modify_melee_damage( damage_electric, 0 ) == Approx( 0 ) );
    }

    GIVEN( "a shock whip extended" ) {
        bionic &shock = install( you, bionic_afs_bio_monowhip_shock );
        REQUIRE( you.activate_bionic( shock ) );

        THEN( "nerve mode shocks on every hit" ) {
            you.recalculate_enchantment_cache();
            CHECK( you.enchantment_cache->modify_melee_damage( damage_electric, 0 ) == Approx( 6 ) );
        }

        WHEN( "inductive mode is switched on" ) {
            bionic *mode = nullptr;
            for( bionic &b : *you.my_bionics ) {
                if( b.id == bionic_afs_bio_monowhip_shock_emp ) {
                    mode = &b;
                }
            }
            REQUIRE( mode != nullptr );
            REQUIRE( you.activate_bionic( *mode ) );
            you.recalculate_enchantment_cache();

            THEN( "the whip stops shocking flesh and the extended whip is kept" ) {
                CHECK( you.enchantment_cache->modify_melee_damage( damage_electric, 0 ) == Approx( 0 ) );
                CHECK( you.get_wielded_item()->typeId() == bionic_afs_bio_monowhip_shock->fake_weapon );
                CHECK( you.get_value( "afs_monowhip_emp_mode" ).str() == "yes" );
            }

            AND_WHEN( "it is switched off again" ) {
                REQUIRE( you.deactivate_bionic( *mode ) );
                you.recalculate_enchantment_cache();
                CHECK( you.enchantment_cache->modify_melee_damage( damage_electric, 0 ) == Approx( 6 ) );
            }
        }
    }
}

TEST_CASE( "inductive_discharge_fries_electronics_and_spares_flesh", "[bionics][monowhip]" )
{
    if( !spell_afs_monowhip_emp_discharge.is_valid() ) {
        return;
    }
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    charge_up( you );
    const tripoint_bub_ms target_pos = you.pos_bub() + tripoint::east * 3;
    spell discharge( spell_afs_monowhip_emp_discharge );

    GIVEN( "a robot three tiles away" ) {
        monster &bot = spawn_test_monster( mon_tankbot.str(), target_pos );
        const int hp = bot.get_hp();
        const units::energy power = you.get_power_level();

        discharge.cast_all_effects( you, target_pos );
        CHECK( bot.get_hp() < hp );
        CHECK( power - you.get_power_level() == 5_kJ );
        CHECK( you.has_effect( effect_afs_monowhip_emp_recharge ) );

        THEN( "a second hit inside 5 seconds does nothing" ) {
            const int hp_after = bot.get_hp();
            const units::energy power_after = you.get_power_level();
            discharge.cast_all_effects( you, target_pos );
            CHECK( bot.get_hp() == hp_after );
            CHECK( you.get_power_level() == power_after );
        }
    }

    GIVEN( "a zombie three tiles away" ) {
        monster &zed = spawn_test_monster( mon_zombie.str(), target_pos );
        const int hp = zed.get_hp();
        const units::energy power = you.get_power_level();
        discharge.cast_all_effects( you, target_pos );
        CHECK( zed.get_hp() == hp );
        CHECK( you.get_power_level() == power );
        CHECK_FALSE( you.has_effect( effect_afs_monowhip_emp_recharge ) );
    }

    GIVEN( "a robot but less than 5 kJ of power" ) {
        monster &bot = spawn_test_monster( mon_tankbot.str(), target_pos );
        const int hp = bot.get_hp();
        you.set_power_level( 4_kJ );
        discharge.cast_all_effects( you, target_pos );
        CHECK( bot.get_hp() == hp );
        CHECK( you.get_power_level() == 4_kJ );
    }
}

TEST_CASE( "arcana_whip_refits_use_up_a_monofilament_whip_cbm", "[bionics][monowhip][recipe]" )
{
    if( !itype_afs_bio_monowhip_cf.is_valid() ) {
        return;
    }
    for( const recipe_id &rid : {
             recipe_afs_bio_monowhip_cf, recipe_afs_bio_monowhip_sanguine, recipe_afs_bio_monowhip_keeper
         } ) {
        CAPTURE( rid.str() );
        REQUIRE( rid.is_valid() );
        const requirement_data &reqs = rid->simple_requirements();
        bool uses_whip = false;
        for( const std::vector<item_comp> &alternatives : reqs.get_components() ) {
            for( const item_comp &comp : alternatives ) {
                if( comp.type == itype_afs_bio_monowhip ) {
                    uses_whip = true;
                }
            }
        }
        CHECK( uses_whip );
    }
    CHECK( itype_afs_bio_monowhip_sanguine.is_valid() );
    CHECK( itype_afs_bio_monowhip_keeper.is_valid() );
}
