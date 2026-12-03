#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "item.h"
#include "item_group.h"
#include "itype.h"
#include "map.h"
#include "map_helpers.h"
#include "player_helpers.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "type_id.h"

static const ammotype ammo_battery( "battery" );

static const item_group_id Item_spawn_data_elecsto_pcs( "elecsto_pcs" );
static const item_group_id Item_spawn_data_lab_dorm( "lab_dorm" );
static const item_group_id Item_spawn_data_science( "science" );

// Aftershock items; these tests only run when Aftershock is loaded
static const itype_id itype_afs_atomic_laptop( "afs_atomic_laptop" );
static const itype_id itype_afs_atomic_laptop_screen_lit( "afs_atomic_laptop_screen_lit" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_laptop( "laptop" );
static const itype_id itype_RAM( "RAM" );

static const quality_id qual_MODEL_MEMORY( "MODEL_MEMORY" );

static const recipe_id recipe_afs_atomic_laptop( "afs_atomic_laptop" );

TEST_CASE( "atomic_laptop_recharges_itself", "[atomic_laptop]" )
{
    if( !itype_afs_atomic_laptop.is_valid() ) {
        return;
    }
    clear_map();
    clear_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = get_player_character().pos_bub() + tripoint_rel_ms( 2, 0, 0 );

    item laptop( itype_afs_atomic_laptop );
    const int capacity = laptop.ammo_capacity( ammo_battery );
    REQUIRE( capacity == item( itype_laptop ).ammo_capacity( ammo_battery ) );
    laptop.ammo_set( itype_battery, 0 );
    item &placed = here.add_item( pos, laptop );
    REQUIRE( placed.ammo_remaining() == 0 );
    CHECK( placed.needs_processing() );

    SECTION( "lying on the ground, it gains 1 kJ per minute" ) {
        for( int i = 0; i < to_turns<int>( 10_minutes ); i++ ) {
            calendar::turn += 1_turns;
            placed.process( here, nullptr, pos );
        }
        CHECK( placed.ammo_remaining() == 10 );
    }

    SECTION( "it stops once its battery is full" ) {
        placed.ammo_set( itype_battery, capacity );
        for( int i = 0; i < to_turns<int>( 5_minutes ); i++ ) {
            calendar::turn += 1_turns;
            placed.process( here, nullptr, pos );
        }
        CHECK( placed.ammo_remaining() == capacity );
    }
}

TEST_CASE( "atomic_laptop_stays_atomic_and_stands_in_for_a_laptop", "[atomic_laptop]" )
{
    if( !itype_afs_atomic_laptop.is_valid() ) {
        return;
    }
    for( const itype_id &type : {
             itype_afs_atomic_laptop, itype_afs_atomic_laptop_screen_lit
         } ) {
        CAPTURE( type.str() );
        REQUIRE( type->tool );
        CHECK( type->tool->subtype == itype_laptop );
        CHECK( item( type ).has_relic_recharge() );
    }
    CHECK( ( itype_afs_atomic_laptop_screen_lit->revert_to == itype_afs_atomic_laptop ) );

    CHECK( item_group::group_contains_item( Item_spawn_data_elecsto_pcs, itype_afs_atomic_laptop ) );
    CHECK( item_group::group_contains_item( Item_spawn_data_lab_dorm, itype_afs_atomic_laptop ) );
    CHECK( item_group::group_contains_item( Item_spawn_data_science, itype_afs_atomic_laptop ) );
}

TEST_CASE( "converting_a_laptop_to_atomic_adds_memory_and_keeps_its_files", "[atomic_laptop]" )
{
    if( !itype_afs_atomic_laptop.is_valid() ) {
        return;
    }
    const recipe &conversion = recipe_afs_atomic_laptop.obj();
    CHECK( conversion.has_flag( "MERGE_EFILES" ) );
    // Four more memory sticks take it from the laptop's 16 GB to 64 GB
    bool adds_memory = false;
    for( const std::vector<item_comp> &alternatives :
         conversion.simple_requirements().get_components() ) {
        for( const item_comp &comp : alternatives ) {
            adds_memory |= comp.type == itype_RAM && comp.count == 4;
        }
    }
    CHECK( adds_memory );
    CHECK( item( itype_afs_atomic_laptop ).get_quality( qual_MODEL_MEMORY ) == 64 );
    CHECK( item( itype_laptop ).get_quality( qual_MODEL_MEMORY ) == 16 );
}
