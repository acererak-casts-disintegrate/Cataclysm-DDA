#include <optional>
#include <utility>
#include <vector>

#include "ai_model.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "itype.h"
#include "map.h"
#include "map_helpers.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "point.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "ret_val.h"
#include "skill.h"
#include "type_id.h"
#include "veh_appliance.h"
#include "vpart_position.h"

static const itype_id itype_ai_model_general( "ai_model_general" );
static const itype_id itype_ai_model_lab( "ai_model_lab" );
static const itype_id itype_ai_model_large( "ai_model_large" );
static const itype_id itype_ai_model_unfiltered( "ai_model_unfiltered" );
static const itype_id itype_ai_model_workstation( "ai_model_workstation" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_compute_rack_8_on( "compute_rack_8_on" );
static const itype_id itype_gaming_pc( "gaming_pc" );
static const itype_id itype_laptop( "laptop" );
static const itype_id itype_test_storage_battery( "test_storage_battery" );

static const recipe_id recipe_coilgun( "coilgun" );
static const recipe_id recipe_crack( "crack" );
static const recipe_id recipe_electrohack( "electrohack" );
static const recipe_id recipe_prac_ai_tutoring_electronics( "prac_ai_tutoring_electronics" );

static const skill_id skill_electronics( "electronics" );

static const vpart_id vpart_ap_test_storage_battery( "ap_test_storage_battery" );

// A charged machine of @p type holding the given model files
static item machine_with( const itype_id &type, const std::vector<itype_id> &models )
{
    item machine( type );
    if( machine.ammo_capacity( ammotype( "battery" ) ) > 0 ) {
        machine.ammo_set( itype_battery );
    }
    for( const itype_id &model : models ) {
        REQUIRE( machine.put_in( item( model ), pocket_type::E_FILE_STORAGE ).success() );
    }
    return machine;
}

static inventory inventory_of( const item &it )
{
    inventory inv;
    inv.add_item( it );
    return inv;
}

TEST_CASE( "ai_models_run_only_where_they_fit", "[ai_model]" )
{
    const item general( itype_ai_model_general );
    const item workstation( itype_ai_model_workstation );
    const item large( itype_ai_model_large );
    const item lab( itype_ai_model_lab );
    using ai_models::run_speed;

    SECTION( "a charged laptop runs a compact model but not a midsize one" ) {
        const ai_models::machine_memory memory = ai_models::best_machine_memory(
                    inventory_of( machine_with( itype_laptop, {} ) ), nullptr );
        CHECK( memory.fast == 16 );
        CHECK( ai_models::speed_on( general, memory ) == run_speed::fast );
        CHECK( ai_models::speed_on( workstation, memory ) == run_speed::unavailable );
    }
    SECTION( "a flat laptop runs nothing" ) {
        item flat( itype_laptop );
        flat.ammo_set( itype_battery, 0 );
        CHECK( ai_models::best_machine_memory( inventory_of( flat ), nullptr ).fast == 0 );
    }
    SECTION( "a gaming computer's overflow memory runs a large model slowly" ) {
        // 32 GB on the graphics card and 64 GB of system memory
        const ai_models::machine_memory memory{ 32, 96 };
        CHECK( ai_models::speed_on( workstation, memory ) == run_speed::fast );
        CHECK( ai_models::speed_on( large, memory ) == run_speed::slow );
        CHECK( ai_models::speed_on( lab, memory ) == run_speed::unavailable );
    }
    SECTION( "only a compute node runs the lab model" ) {
        CHECK( ai_models::speed_on( lab, { 128, 128 } ) == run_speed::unavailable );
        CHECK( ai_models::speed_on( lab, { 640, 2640 } ) == run_speed::fast );
    }
}

TEST_CASE( "ai_models_count_as_tools_only_where_they_can_run", "[ai_model]" )
{
    const inventory runs = inventory_of( machine_with( itype_laptop, { itype_ai_model_general } ) );
    CHECK( runs.has_tools( itype_ai_model_general, 1 ) );
    const inventory too_big = inventory_of( machine_with( itype_laptop, { itype_ai_model_workstation } ) );
    CHECK_FALSE( too_big.has_tools( itype_ai_model_workstation, 1 ) );
}

TEST_CASE( "filtered_models_refuse_weapons_drugs_and_hacking", "[ai_model]" )
{
    const item general( itype_ai_model_general );
    const item unfiltered( itype_ai_model_unfiltered );
    const item lab( itype_ai_model_lab );
    for( const recipe_id &restricted : {
             recipe_coilgun, recipe_crack, recipe_electrohack
         } ) {
        CAPTURE( restricted.str() );
        CHECK( ai_models::refuses( general, *restricted ) );
        CHECK_FALSE( ai_models::refuses( unfiltered, *restricted ) );
        CHECK_FALSE( ai_models::refuses( lab, *restricted ) );
    }
    CHECK_FALSE( ai_models::knows( general, *recipe_crack ) );
    CHECK( ai_models::knows( lab, *recipe_crack ) );

    // An everyday food recipe within the general model's reach
    const recipe *food = nullptr;
    for( const auto &entry : recipe_dict ) {
        if( entry.second.category == crafting_category_id( "CC_FOOD" ) && entry.second.difficulty == 2 &&
            !entry.second.is_practice() ) {
            food = &entry.second;
            break;
        }
    }
    REQUIRE( food != nullptr );
    CHECK( ai_models::knows( general, *food ) );
}

TEST_CASE( "runnable_models_guide_the_crafter_through_recipes", "[ai_model]" )
{
    clear_avatar();
    Character &you = get_player_character();
    const inventory inv = inventory_of( machine_with( itype_compute_rack_8_on, {
        itype_ai_model_unfiltered
    } ) );
    you.set_knowledge_level( recipe_electrohack->skill_used, 10 );
    bool found = false;
    for( const std::pair<const recipe *, int> &referenced : ai_models::referenced_recipes( inv,
            you ) ) {
        found |= referenced.first == &*recipe_electrohack;
    }
    // The unfiltered model refuses nothing
    CHECK( found );
}

TEST_CASE( "ai_assist_speeds_up_only_the_computer_share_of_a_task", "[ai_model]" )
{
    clear_avatar();
    const Character &you = get_player_character();
    REQUIRE( recipe_coilgun->ai_assist == Approx( 0.15f ) );
    // The general model refuses to help with a weapon
    const inventory filtered = inventory_of( machine_with( itype_compute_rack_8_on, {
        itype_ai_model_general
    } ) );
    CHECK( ai_models::assist_multiplier( *recipe_coilgun, filtered, you ) == Approx( 1.0f ) );
    // The unfiltered model does: 1 / ( 0.85 + 0.15 / 1.6 )
    const inventory unfiltered = inventory_of( machine_with( itype_compute_rack_8_on, {
        itype_ai_model_unfiltered
    } ) );
    CHECK( ai_models::assist_multiplier( *recipe_coilgun, unfiltered, you ) ==
           Approx( 1.0f / ( 0.85f + 0.15f / 1.6f ) ) );
}

TEST_CASE( "ai_tutoring_teaches_theory_up_to_the_models_limit", "[ai_model]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    you.i_add( machine_with( itype_laptop, { itype_ai_model_general } ) );
    you.invalidate_crafting_inventory();
    REQUIRE( ai_models::best_tutor( skill_electronics, you.crafting_inventory(),
                                    you ).first == 2 );

    const recipe &tutoring = *recipe_prac_ai_tutoring_electronics;
    item craft( &tutoring, 1, item_components(), {} );
    REQUIRE( you.get_knowledge_level( skill_electronics ) == 0 );
    for( int hour = 0; hour < 100; hour++ ) {
        you.craft_skill_gain( craft, 3600 );
    }
    // Theory only, and no further than the general model can take it
    CHECK( you.get_knowledge_level( skill_electronics ) == 2 );
    CHECK( you.get_skill_level( skill_electronics ) == 0 );
}

TEST_CASE( "ai_tutoring_slows_when_the_model_overflows_into_slow_memory", "[ai_model]" )
{
    const auto tutoring_speed = []( const itype_id & model ) {
        clear_avatar();
        clear_map();
        set_time_to_day();
        map &here = get_map();
        Character &you = get_player_character();
        const tripoint_bub_ms battery_pos = you.pos_bub() + tripoint_rel_ms( 1, 0, 0 );
        REQUIRE( place_appliance( here, battery_pos, vpart_ap_test_storage_battery, you,
                                  item( itype_test_storage_battery ) ) );
        item &pc = here.add_item( you.pos_bub() + tripoint_rel_ms( 2, 0, 0 ),
                                  machine_with( itype_gaming_pc, { model } ) );
        REQUIRE( pc.link_to( here.veh_at( battery_pos ), link_state::automatic ).success() );
        you.invalidate_crafting_inventory();
        return you.crafting_speed_multiplier( *recipe_prac_ai_tutoring_electronics );
    };
    // The workstation model fits the graphics card; the large model overflows into system memory
    const float fast = tutoring_speed( itype_ai_model_workstation );
    REQUIRE( fast > 0.0f );
    CHECK( tutoring_speed( itype_ai_model_large ) == Approx( fast * ai_models::slow_memory_speed ) );
}
