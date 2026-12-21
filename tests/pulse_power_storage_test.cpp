#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "item_factory.h"
#include "itype.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "type_id.h"
#include "units.h"

static const itype_id itype_afs_energy_storage_2( "afs_energy_storage_2" );
static const itype_id itype_afs_energy_storage_3( "afs_energy_storage_3" );
static const itype_id itype_capacitor_bank_salvaged( "capacitor_bank_salvaged" );
static const itype_id itype_high_density_capacitor( "high_density_capacitor" );

// One unit of pulse_power_storage is three salvaged banks, about 30 kJ
static constexpr int banks_per_unit = 3;
static constexpr double kj_per_unit = 30.0;

static std::map<itype_id, int> counts_in_group( const std::vector<item_comp> &group )
{
    std::map<itype_id, int> counts;
    for( const item_comp &comp : group ) {
        counts[comp.type] += comp.count;
    }
    return counts;
}

TEST_CASE( "capacitor_alternatives_hold_the_same_energy", "[recipe][crafting]" )
{
    const bool has_ultracapacitors = item_controller->has_template( itype_afs_energy_storage_2 ) &&
                                     item_controller->has_template( itype_afs_energy_storage_3 );
    int groups_checked = 0;
    for( const auto &entry : recipe_dict ) {
        const recipe &r = entry.second;
        for( const std::vector<item_comp> &group : r.simple_requirements().get_components() ) {
            std::map<itype_id, int> counts = counts_in_group( group );
            const int banks = counts[itype_capacitor_bank_salvaged];
            if( banks == 0 ) {
                continue;
            }
            CAPTURE( r.ident().str() );
            ++groups_checked;
            REQUIRE( banks % banks_per_unit == 0 );
            const int units = banks / banks_per_unit;
            CHECK( counts[itype_high_density_capacitor] == units );
            if( has_ultracapacitors ) {
                CHECK( counts[itype_afs_energy_storage_2] == units );
                if( counts[itype_afs_energy_storage_3] > 0 ) {
                    CHECK( counts[itype_afs_energy_storage_3] * 4 == units );
                }
            }
        }
    }
    CHECK( groups_checked > 0 );
}

TEST_CASE( "weapon_recipes_store_enough_energy_for_one_shot", "[recipe][crafting]" )
{
    int recipes_checked = 0;
    for( const auto &entry : recipe_dict ) {
        const recipe &r = entry.second;
        // Blueprints and some mod recipes name results that are not items
        if( !item_controller->has_template( r.result() ) ) {
            continue;
        }
        const itype *result = item_controller->find_template( r.result() );
        if( !result->gun || result->gun->energy_drain <= 0_kJ ) {
            continue;
        }
        int units = 0;
        for( const std::vector<item_comp> &group : r.simple_requirements().get_components() ) {
            units += counts_in_group( group )[itype_capacitor_bank_salvaged] / banks_per_unit;
        }
        if( units == 0 ) {
            continue;
        }
        CAPTURE( r.ident().str() );
        ++recipes_checked;
        const double drain_kj = units::to_joule( result->gun->energy_drain ) / 1000.0;
        CHECK( units == static_cast<int>( std::ceil( drain_kj / kj_per_unit ) ) );
    }
    CHECK( recipes_checked > 0 );
}
