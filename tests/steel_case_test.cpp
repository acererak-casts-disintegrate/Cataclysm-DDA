#include <string>

#include "avatar.h"
#include "cata_catch.h"
#include "character.h"
#include "flag.h"
#include "item.h"
#include "itype.h"
#include "player_helpers.h"
#include "type_id.h"

static const fault_id fault_gun_chamber_spent( "fault_gun_chamber_spent" );

static const itype_id itype_9mmfmj( "9mmfmj" );
static const itype_id itype_9mmfmj_steel( "9mmfmj_steel" );
static const itype_id itype_glock_19( "glock_19" );
static const itype_id itype_test_9mm_sintered( "test_9mm_sintered" );

static item loaded_glock( const itype_id &ammo )
{
    item gun( itype_glock_19 );
    // Suppress the random jams and misfires so only the case effects are measured
    gun.set_flag( flag_NEVER_JAMS );
    gun.ammo_set( ammo );
    REQUIRE( gun.ammo_data() != nullptr );
    REQUIRE( gun.ammo_data()->get_id() == ammo );
    REQUIRE( gun.faults_potential().count( fault_gun_chamber_spent ) );
    return gun;
}

static int dirt_after_shots( const itype_id &ammo, int shots )
{
    clear_avatar();
    Character &guy = get_avatar();
    item gun = loaded_glock( ammo );
    for( int i = 0; i < shots; ++i ) {
        guy.handle_gun_damage( gun );
    }
    return gun.get_var( "dirt", 0 );
}

static bool extraction_fails_within( const itype_id &ammo, int shots )
{
    clear_avatar();
    Character &guy = get_avatar();
    item gun = loaded_glock( ammo );
    for( int i = 0; i < shots; ++i ) {
        guy.handle_gun_damage( gun );
        if( gun.has_fault( fault_gun_chamber_spent ) ) {
            return true;
        }
    }
    return false;
}

TEST_CASE( "steel_and_sintered_cases_foul_guns_faster", "[ranged][ammo][fouling]" )
{
    CHECK( dirt_after_shots( itype_9mmfmj, 100 ) == 100 );
    CHECK( dirt_after_shots( itype_9mmfmj_steel, 100 ) == 200 );
    CHECK( dirt_after_shots( itype_test_9mm_sintered, 100 ) == 1000 );
}

TEST_CASE( "sintered_cases_stick_in_the_chamber", "[ranged][ammo][fouling]" )
{
    // Brass never fails to extract from a gun that cycles properly
    CHECK_FALSE( extraction_fails_within( itype_9mmfmj, 2000 ) );
    // At 1-4 % per shot, 2000 sintered shots fail to stick with probability below 1e-8
    CHECK( extraction_fails_within( itype_test_9mm_sintered, 2000 ) );
}
