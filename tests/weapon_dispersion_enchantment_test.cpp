#include "cata_catch.h"
#include "character.h"
#include "dispersion.h"
#include "item.h"
#include "item_location.h"
#include "player_helpers.h"
#include "type_id.h"

static const itype_id itype_test_glock( "test_glock" );
static const itype_id itype_test_glock_aim_assist( "test_glock_aim_assist" );

static double wielded_dispersion( Character &you, const itype_id &gun_id )
{
    you.remove_weapon();
    item gun( gun_id );
    REQUIRE( you.wield( gun ) );
    you.recalculate_enchantment_cache();
    return you.get_weapon_dispersion( *you.get_wielded_item() ).max();
}

// WEAPON_DISPERSION multipliers add, so stacked reductions can pass -100%.  A negative multiplier
// made shots miss by negative distances, which raised critical hits the worse the shot.
TEST_CASE( "stacked_dispersion_reductions_stop_at_ninety_percent", "[ranged][enchantments]" )
{
    clear_avatar();
    Character &you = get_player_character();
    const double plain = wielded_dispersion( you, itype_test_glock );
    REQUIRE( plain > 0.0 );
    const double assisted = wielded_dispersion( you, itype_test_glock_aim_assist );
    CHECK( assisted > 0.0 );
    CHECK( assisted == Approx( plain * 0.1 ) );
    clear_avatar();
}
