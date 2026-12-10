#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "item.h"
#include "itype.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "type_id.h"
#include "units.h"

static const itype_id itype_scrap( "scrap" );
static const itype_id itype_steel_chunk( "steel_chunk" );
static const itype_id itype_steel_swarf( "steel_swarf" );

static const recipe_id recipe_case_die_set( "case_die_set" );
static const recipe_id recipe_steel_briquette( "steel_briquette" );
static const recipe_id recipe_steel_chunk_melted_briquette( "steel_chunk_melted_briquette" );
static const recipe_id recipe_steel_chunk_melted_swarf( "steel_chunk_melted_swarf" );

// Grams of iron or steel in one unit (one charge, for items counted by charges) of an item,
// taking material portions as fractions of the item's mass.
static double ferrous_grams( const itype_id &id )
{
    static const std::set<std::string> ferrous = {
        "steel", "budget_steel", "lc_steel", "mc_steel", "hc_steel", "ch_steel", "qt_steel", "iron"
    };
    const itype *type = item::find_type( id );
    if( type->mat_portion_total <= 0 ) {
        return 0.0;
    }
    int portion = 0;
    for( const std::pair<const material_id, int> &mat : type->materials ) {
        if( ferrous.count( mat.first.str() ) ) {
            portion += mat.second;
        }
    }
    return units::to_milligram( type->weight ) / 1000.0 * portion / type->mat_portion_total;
}

// The least iron or steel a recipe can consume: the cheapest alternative of each component group.
static double min_ferrous_input( const recipe &rec )
{
    double total = 0.0;
    for( const std::vector<item_comp> &group : rec.simple_requirements().get_components() ) {
        double cheapest = -1.0;
        for( const item_comp &comp : group ) {
            const double grams = ferrous_grams( comp.type ) * comp.count;
            if( cheapest < 0.0 || grams < cheapest ) {
                cheapest = grams;
            }
        }
        total += std::max( cheapest, 0.0 );
    }
    return total;
}

static double ferrous_output( const recipe &rec )
{
    double total = ferrous_grams( rec.result() ) * rec.makes_amount();
    for( const std::pair<const itype_id, int> &bp : rec.get_byproducts() ) {
        total += ferrous_grams( bp.first ) * bp.second;
    }
    return total;
}

TEST_CASE( "steel_swarf_byproducts_conserve_steel", "[crafting][recipes]" )
{
    REQUIRE( ferrous_grams( itype_steel_swarf ) == Approx( 1.0 ) );

    int swarf_recipes = 0;
    for( const std::pair<const recipe_id, recipe> &entry : recipe_dict ) {
        const recipe &rec = entry.second;
        // Mods such as Generic Guns hide recipes by marking them obsolete
        if( rec.obsolete ) {
            continue;
        }
        const std::map<itype_id, int> bps = rec.get_byproducts();
        if( !bps.count( itype_steel_swarf ) ) {
            continue;
        }
        ++swarf_recipes;
        CAPTURE( rec.ident().str() );
        const double in = min_ferrous_input( rec );
        const double out = ferrous_output( rec );
        CAPTURE( in );
        CAPTURE( out );
        // Swarf only accounts for steel cut away, so it can never create steel.
        CHECK( out <= in + 0.01 );
        // And it should account for most of what is cut away, not a token amount.
        CHECK( out >= in * 0.9 );
    }
    // Core alone has the case die set, plus eleven steel case recipes unless Generic Guns hides them.
    CHECK( swarf_recipes >= 1 );
}

TEST_CASE( "steel_swarf_melts_like_brass_swarf", "[crafting][recipes]" )
{
    const recipe &loose = recipe_steel_chunk_melted_swarf.obj();
    const recipe &baled = recipe_steel_chunk_melted_briquette.obj();
    const recipe &press = recipe_steel_briquette.obj();

    REQUIRE( loose.result() == itype_steel_chunk );
    REQUIRE( baled.result() == itype_steel_chunk );
    CHECK( loose.get_byproducts().at( itype_scrap ) == 1 );
    CHECK( baled.get_byproducts().at( itype_scrap ) == 1 );

    // Loose swarf: 360 g in, 300 g out.  Briquettes: 320 g in, 300 g out.
    CHECK( min_ferrous_input( loose ) == Approx( 360.0 ) );
    CHECK( ferrous_output( loose ) == Approx( 300.0 ) );
    CHECK( min_ferrous_input( press ) == Approx( 320.0 ) );
    CHECK( ferrous_output( press ) == Approx( 320.0 ) );
    CHECK( min_ferrous_input( baled ) == Approx( 320.0 ) );
    CHECK( ferrous_output( baled ) == Approx( 300.0 ) );
}

TEST_CASE( "case_die_set_is_machined_from_enough_steel", "[crafting][recipes]" )
{
    const recipe &dies = recipe_case_die_set.obj();
    CHECK( min_ferrous_input( dies ) == Approx( 5000.0 ) );
    CHECK( ferrous_output( dies ) == Approx( 5000.0 ) );
    CHECK( dies.get_byproducts().at( itype_steel_swarf ) == 1000 );
}
