#include "cata_catch.h"
#include "damage.h"
#include "item.h"
#include "itype.h"
#include "type_id.h"
#include "units.h"

static const itype_id itype_20x66_frag( "20x66_frag" );
static const itype_id itype_20x66_slug( "20x66_slug" );
static const itype_id itype_308( "308" );
static const itype_id itype_m1a( "m1a" );
static const itype_id itype_reloaded_308( "reloaded_308" );

static double damage_from_barrel( const itype_id &ammo, const units::length &barrel )
{
    return ammo->ammo->damage.di_considering_length( barrel ).total_damage();
}

// A gun with a barrel length takes ammo damage from the round's barrel table, so a proportional
// damage change has to scale the table too.  Until 2026-12-10 it scaled only the base amount,
// and every handload did full factory damage from such guns.
TEST_CASE( "proportional_ammo_damage_scales_barrel_tables", "[ammo][item]" )
{
    const units::length m1a_barrel = item( itype_m1a ).barrel_length();
    REQUIRE( m1a_barrel > 0_mm );
    for( const units::length &barrel : {
             m1a_barrel, units::from_millimeter( 100 )
         } ) {
        CAPTURE( units::to_millimeter( barrel ) );
        const double factory = damage_from_barrel( itype_308, barrel );
        REQUIRE( factory > 0.0 );
        // reloaded_308 copies 308 with a proportional damage amount of 0.9.
        CHECK( damage_from_barrel( itype_reloaded_308, barrel ) == Approx( 0.9 * factory ).margin(
                   0.1 ) );
    }
    // 20x66_frag copies 20x66_slug with a proportional damage amount of 0.25; Rivtech shotgun
    // barrels are 470 mm.
    const double slug = damage_from_barrel( itype_20x66_slug, units::from_millimeter( 470 ) );
    REQUIRE( slug > 0.0 );
    CHECK( damage_from_barrel( itype_20x66_frag, units::from_millimeter( 470 ) ) ==
           Approx( 0.25 * slug ).margin( 0.1 ) );
}
