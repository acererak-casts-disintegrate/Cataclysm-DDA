#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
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
#include "recipe_dictionary.h"
#include "requirements.h"
#include "type_id.h"
#include "veh_appliance.h"
#include "vpart_position.h"

static const ammotype ammo_battery( "battery" );

static const itype_id itype_gaming_pc( "gaming_pc" );
static const itype_id itype_graphics_card( "graphics_card" );
static const itype_id itype_laptop( "laptop" );
static const itype_id itype_office_pc( "office_pc" );
static const itype_id itype_test_storage_battery( "test_storage_battery" );

static const item_group_id Item_spawn_data_SUS_office_desk( "SUS_office_desk" );
static const item_group_id Item_spawn_data_consumer_electronics( "consumer_electronics" );
static const item_group_id Item_spawn_data_elecsto_diy( "elecsto_diy" );
static const item_group_id Item_spawn_data_elecsto_pcs( "elecsto_pcs" );
static const item_group_id Item_spawn_data_home_gaming_pc( "home_gaming_pc" );
static const item_group_id Item_spawn_data_internet_cafe_pc( "internet_cafe_pc" );

static const vpart_id vpart_ap_test_storage_battery( "ap_test_storage_battery" );

TEST_CASE( "desktop_pcs_spawn_where_expected", "[desktop_pc]" )
{
    CHECK( item_group::group_contains_item( Item_spawn_data_SUS_office_desk, itype_office_pc ) );
    CHECK_FALSE( item_group::group_contains_item( Item_spawn_data_SUS_office_desk, itype_gaming_pc ) );
    for( const item_group_id &shop : {
             Item_spawn_data_elecsto_pcs, Item_spawn_data_consumer_electronics
         } ) {
        CAPTURE( shop.str() );
        CHECK( item_group::group_contains_item( shop, itype_office_pc ) );
        CHECK( item_group::group_contains_item( shop, itype_gaming_pc ) );
    }
    CHECK( item_group::group_contains_item( Item_spawn_data_home_gaming_pc, itype_gaming_pc ) );
    CHECK( item_group::group_contains_item( Item_spawn_data_internet_cafe_pc, itype_gaming_pc ) );
    // Electronics shops sell graphics cards on their own, beside the prebuilt machines and parts
    CHECK( item_group::group_contains_item( Item_spawn_data_elecsto_pcs, itype_graphics_card ) );
    CHECK( item_group::group_contains_item( Item_spawn_data_elecsto_diy, itype_graphics_card ) );
}

TEST_CASE( "desktop_pcs_stand_in_for_laptops_and_break_down_into_parts", "[desktop_pc]" )
{
    for( const itype_id &pc : {
             itype_office_pc, itype_gaming_pc
         } ) {
        CAPTURE( pc.str() );
        REQUIRE( pc->tool );
        CHECK( pc->tool->subtype == itype_laptop );
        CHECK( item( pc ).is_estorage() );
        // No battery: desktops run only on cable power
        CHECK( item( pc ).ammo_capacity( ammo_battery ) == 0 );

        const recipe &uncraft = recipe_dictionary::get_uncraft( pc );
        REQUIRE( !uncraft.is_null() );
        bool has_graphics_card = false;
        for( const std::vector<item_comp> &alternatives :
             uncraft.simple_requirements().get_components() ) {
            for( const item_comp &comp : alternatives ) {
                has_graphics_card |= comp.type == itype_graphics_card;
            }
        }
        CHECK( has_graphics_card == ( pc == itype_gaming_pc ) );
    }
}

TEST_CASE( "desktop_pcs_have_charge_only_while_plugged_in", "[desktop_pc]" )
{
    clear_map();
    clear_avatar();
    map &here = get_map();
    Character &you = get_player_character();
    const tripoint_bub_ms battery_pos = you.pos_bub() + tripoint_rel_ms( 1, 0, 0 );
    REQUIRE( place_appliance( here, battery_pos, vpart_ap_test_storage_battery, you,
                              item( itype_test_storage_battery ) ) );

    item &pc = here.add_item( you.pos_bub() + tripoint_rel_ms( 2, 0, 0 ), item( itype_office_pc ) );
    CHECK( pc.ammo_remaining_linked( here, nullptr ) == 0 );
    CHECK_FALSE( pc.ammo_sufficient( &you ) );

    REQUIRE( pc.link_to( here.veh_at( battery_pos ), link_state::automatic ).success() );
    CHECK( pc.ammo_remaining_linked( here, nullptr ) > 0 );
    CHECK( pc.ammo_sufficient( &you ) );
}
