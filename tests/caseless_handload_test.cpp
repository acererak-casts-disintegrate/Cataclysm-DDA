#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "damage.h"
#include "item.h"
#include "itype.h"
#include "recipe.h"
#include "requirements.h"
#include "type_id.h"
#include "units.h"

// Homemade caseless ammunition: the bootleg rounds in core and the printed rounds from the
// 3D Printing mod (which these tests skip when it is not loaded).

static const flag_id json_flag_CASELESS_ROUNDS( "CASELESS_ROUNDS" );

static const itype_id itype_20x66_beanbag( "20x66_beanbag" );
static const itype_id itype_20x66_bootleg_flechette( "20x66_bootleg_flechette" );
static const itype_id itype_20x66_bootleg_shot( "20x66_bootleg_shot" );
static const itype_id itype_20x66_bootleg_slug( "20x66_bootleg_slug" );
static const itype_id itype_20x66_flechette( "20x66_flechette" );
static const itype_id itype_20x66_printed_slug( "20x66_printed_slug" );
static const itype_id itype_20x66_slug( "20x66_slug" );
static const itype_id itype_3d_printer_advanced( "3d_printer_advanced" );
static const itype_id itype_3d_printer_basic( "3d_printer_basic" );
static const itype_id itype_8mm_bootleg( "8mm_bootleg" );
static const itype_id itype_8mm_fmj( "8mm_fmj" );
static const itype_id itype_8mm_printed( "8mm_printed" );
static const itype_id itype_gunpowder( "gunpowder" );
static const itype_id itype_gunpowder_artillery( "gunpowder_artillery" );
static const itype_id itype_gunpowder_large_rifle( "gunpowder_large_rifle" );
static const itype_id itype_gunpowder_magnum_pistol( "gunpowder_magnum_pistol" );
static const itype_id itype_gunpowder_pistol( "gunpowder_pistol" );
static const itype_id itype_gunpowder_rifle( "gunpowder_rifle" );
static const itype_id itype_gunpowder_shotgun( "gunpowder_shotgun" );
static const itype_id itype_paste_extruder_head( "paste_extruder_head" );

static const recipe_id recipe_20x66_bootleg_flechette( "20x66_bootleg_flechette" );
static const recipe_id recipe_20x66_bootleg_shot( "20x66_bootleg_shot" );
static const recipe_id recipe_20x66_bootleg_slug( "20x66_bootleg_slug" );
static const recipe_id
recipe_20x66_printed_slug_printed_around( "20x66_printed_slug_printed_around" );
static const recipe_id recipe_20x66_propellant_block( "20x66_propellant_block" );
static const recipe_id recipe_8mm_bootleg( "8mm_bootleg" );
static const recipe_id recipe_8mm_printed_printed_around( "8mm_printed_printed_around" );
static const recipe_id recipe_8x40_propellant_block( "8x40_propellant_block" );
static const recipe_id recipe_reloaded_5x50dart( "reloaded_5x50dart" );

static const std::set<itype_id> smokeless_powders = {
    itype_gunpowder, itype_gunpowder_artillery, itype_gunpowder_large_rifle,
    itype_gunpowder_magnum_pistol, itype_gunpowder_pistol, itype_gunpowder_rifle,
    itype_gunpowder_shotgun
};

static bool printing_mod_loaded()
{
    return itype_3d_printer_basic.is_valid();
}

// Generic Guns marks these recipes obsolete and Classic Zombies blacklists their results, which
// removes them; there is nothing to check then.  obj() hands back an empty placeholder recipe for an
// obsolete one, so compare its id.
static bool recipe_in_play( const recipe_id &id )
{
    return id.is_valid() && id.obj().ident() == id && !id->is_blacklisted();
}

// The powders a recipe accepts, from its one component group that takes powder
static std::set<itype_id> powders_accepted( const recipe &r )
{
    std::set<itype_id> found;
    int groups = 0;
    for( const std::vector<item_comp> &alternatives : r.simple_requirements().get_components() ) {
        bool powder_group = false;
        for( const item_comp &comp : alternatives ) {
            if( smokeless_powders.count( comp.type ) ) {
                found.insert( comp.type );
                powder_group = true;
            }
        }
        groups += powder_group ? 1 : 0;
    }
    CHECK( groups <= 1 );
    return found;
}

static units::mass lightest_inputs( const recipe &r )
{
    units::mass total = 0_gram;
    for( const std::vector<item_comp> &alternatives : r.simple_requirements().get_components() ) {
        units::mass lightest = units::mass::max();
        for( const item_comp &comp : alternatives ) {
            if( comp.type.is_valid() ) {
                lightest = std::min( lightest, comp.type->weight * comp.count );
            }
        }
        if( lightest != units::mass::max() ) {
            total += lightest;
        }
    }
    return total;
}

static units::mass output_mass( const recipe &r )
{
    units::mass total = 0_gram;
    for( const item &it : r.create_results() ) {
        total += it.weight();
    }
    return total;
}

static int rounds_made( const recipe &r )
{
    int total = 0;
    for( const item &it : r.create_results() ) {
        total += it.count();
    }
    return total;
}

// Damage the round does from a Rivtech shotgun or rifle barrel (the RM120c's is 470 mm)
static double damage_at_470mm( const itype_id &ammo )
{
    return ammo->ammo->damage.di_considering_length( 470_mm ).total_damage();
}

TEST_CASE( "5x50_reloads_take_no_mixed_powder", "[caseless][recipe]" )
{
    // Mixed powder is "thoroughly useless for reloading ammunition"; the restored recipe still
    // accepted it from before upstream split powders into types.
    if( !recipe_in_play( recipe_reloaded_5x50dart ) ) {
        return;
    }
    CHECK( powders_accepted( recipe_reloaded_5x50dart.obj() ) ==
           std::set<itype_id> { itype_gunpowder_magnum_pistol } );
}

TEST_CASE( "bootleg_caseless_recipes", "[caseless][recipe]" )
{
    const avatar &guy = get_avatar();
    struct expected {
        recipe_id id;
        std::set<itype_id> powders;
        int rounds;
    };
    const std::vector<expected> bootlegs = {
        { recipe_8mm_bootleg, { itype_gunpowder_magnum_pistol, itype_gunpowder_rifle }, 40 },
        { recipe_20x66_bootleg_shot, { itype_gunpowder_pistol, itype_gunpowder_shotgun }, 20 },
        { recipe_20x66_bootleg_flechette, { itype_gunpowder_pistol, itype_gunpowder_shotgun }, 10 },
        { recipe_20x66_bootleg_slug, { itype_gunpowder_pistol, itype_gunpowder_shotgun }, 20 },
    };
    for( const expected &e : bootlegs ) {
        CAPTURE( e.id.str() );
        if( !recipe_in_play( e.id ) ) {
            continue;
        }
        const recipe &r = e.id.obj();
        // Hand-pressed blocks keep the powder grains, so the usual handloading classes apply.
        CHECK( powders_accepted( r ) == e.powders );
        CHECK( rounds_made( r ) == e.rounds );
        // 45000 moves in the original recipe, which meant 45 minutes on 6-second turns
        CHECK( r.time_to_craft( guy, recipe_time_flag::ignore_proficiencies ) == 45_minutes );
        // Whichever metal and powder are used, the inputs weigh at least as much as the rounds.
        CAPTURE( units::to_gram( lightest_inputs( r ) ), units::to_gram( output_mass( r ) ) );
        CHECK( lightest_inputs( r ) >= output_mass( r ) );
    }
}

TEST_CASE( "homemade_caseless_rounds_stay_caseless", "[caseless][item]" )
{
    std::vector<itype_id> rounds = {
        itype_8mm_bootleg, itype_20x66_beanbag, itype_20x66_flechette, itype_20x66_bootleg_shot,
        itype_20x66_bootleg_flechette, itype_20x66_bootleg_slug
    };
    if( printing_mod_loaded() ) {
        rounds.push_back( itype_8mm_printed );
        rounds.push_back( itype_20x66_printed_slug );
    }
    for( const itype_id &id : rounds ) {
        CAPTURE( id.str() );
        REQUIRE( id->ammo );
        CHECK( id->has_flag( json_flag_CASELESS_ROUNDS ) );
        CHECK( !id->ammo->casing );
    }
}

TEST_CASE( "homemade_slugs_lose_damage_in_rivtech_barrels", "[caseless][item]" )
{
    // Rivtech shotguns set a barrel length, which replaces a round's base damage with its barrel
    // table, so a proportional damage change must scale the table too.
    const double factory = damage_at_470mm( itype_20x66_slug );
    REQUIRE( factory > 0.0 );
    CHECK( damage_at_470mm( itype_20x66_bootleg_slug ) == Approx( 0.9 * factory ).margin( 1.0 ) );
    if( printing_mod_loaded() ) {
        CHECK( damage_at_470mm( itype_20x66_printed_slug ) == Approx( 0.95 * factory ).margin( 1.0 ) );
        CHECK( damage_at_470mm( itype_8mm_printed ) ==
               Approx( 0.95 * damage_at_470mm( itype_8mm_fmj ) ).margin( 1.0 ) );
    }
}

TEST_CASE( "printed_caseless_propellant_uses_any_printer_and_the_paste_head",
           "[caseless][recipe][3d_printing]" )
{
    if( !printing_mod_loaded() ) {
        return;
    }
    for( const recipe_id &id : {
             recipe_8mm_printed_printed_around, recipe_8x40_propellant_block,
             recipe_20x66_printed_slug_printed_around, recipe_20x66_propellant_block
         } ) {
        CAPTURE( id.str() );
        if( !recipe_in_play( id ) ) {
            continue;
        }
        const recipe &r = id.obj();
        // Dissolving powder in acetone destroys the grain shapes that set its burn rate, so any
        // smokeless powder will do.
        CHECK( powders_accepted( r ) == smokeless_powders );
        bool either_printer = false;
        bool paste_head = false;
        for( const std::vector<tool_comp> &alternatives : r.simple_requirements().get_tools() ) {
            bool basic = false;
            bool advanced = false;
            for( const tool_comp &tool : alternatives ) {
                basic |= tool.type == itype_3d_printer_basic;
                advanced |= tool.type == itype_3d_printer_advanced;
                paste_head |= tool.type == itype_paste_extruder_head;
            }
            // No metal printing here, so no group may demand the advanced printer alone.
            CHECK( basic == advanced );
            either_printer |= basic && advanced;
        }
        CHECK( either_printer );
        CHECK( paste_head );
    }
}
