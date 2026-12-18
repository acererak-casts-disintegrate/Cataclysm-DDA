#include <optional>
#include <utility>
#include <vector>

#include "ai_model.h"
#include "avatar.h"
#include "bionics.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "crafting.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "flag.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "itype.h"
#include "map.h"
#include "map_helpers.h"
#include "math_parser_diag_value.h"
#include "morale_types.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "point.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "skill.h"
#include "talker.h"
#include "type_id.h"
#include "units.h"
#include "veh_appliance.h"
#include "vpart_position.h"

static const bionic_id bio_ar( "bio_ar" );
static const bionic_id bio_inference_coprocessor( "bio_inference_coprocessor" );
static const bionic_id bio_inference_coprocessor_mil( "bio_inference_coprocessor_mil" );
static const bionic_id bio_power_storage( "bio_power_storage" );

static const effect_on_condition_id
effect_on_condition_EOC_ai_chat_companion( "EOC_ai_chat_companion" );
static const effect_on_condition_id
effect_on_condition_EOC_ai_consult_symptoms( "EOC_ai_consult_symptoms" );
static const effect_on_condition_id
effect_on_condition_EOC_ai_decode_lab_archives( "EOC_ai_decode_lab_archives" );
static const effect_on_condition_id
effect_on_condition_EOC_ai_identify_forage( "EOC_ai_identify_forage" );
static const effect_on_condition_id
effect_on_condition_EOC_ai_judge_forage_wrong( "EOC_ai_judge_forage_wrong" );

static const efftype_id effect_ai_chat_tolerance( "ai_chat_tolerance" );
static const efftype_id effect_flu( "flu" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_social_dissatisfied( "social_dissatisfied" );

static const flag_id json_flag_AI_JUDGED_HALLUCINOGENIC( "AI_JUDGED_HALLUCINOGENIC" );
static const flag_id json_flag_AI_JUDGED_POISONOUS( "AI_JUDGED_POISONOUS" );
static const flag_id json_flag_AI_JUDGED_SAFE( "AI_JUDGED_SAFE" );

static const itype_id itype_ai_model_clinical( "ai_model_clinical" );
static const itype_id itype_ai_model_companion( "ai_model_companion" );
static const itype_id itype_ai_model_frontier( "ai_model_frontier" );
static const itype_id itype_ai_model_general( "ai_model_general" );
static const itype_id itype_ai_model_lab( "ai_model_lab" );
static const itype_id itype_ai_model_large( "ai_model_large" );
static const itype_id itype_ai_model_pocket( "ai_model_pocket" );
static const itype_id itype_ai_model_triage( "ai_model_triage" );
static const itype_id itype_ai_model_unfiltered( "ai_model_unfiltered" );
static const itype_id itype_ai_model_vision( "ai_model_vision" );
static const itype_id itype_ai_model_workstation( "ai_model_workstation" );
static const itype_id itype_apple( "apple" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_bio_inference_coprocessor( "bio_inference_coprocessor" );
static const itype_id itype_bio_inference_coprocessor_mil( "bio_inference_coprocessor_mil" );
static const itype_id itype_carrot_wild( "carrot_wild" );
static const itype_id itype_compute_node( "compute_node" );
static const itype_id itype_compute_node_on( "compute_node_on" );
static const itype_id itype_compute_node_uncapped( "compute_node_uncapped" );
static const itype_id itype_compute_rack_8_on( "compute_rack_8_on" );
static const itype_id itype_gaming_pc( "gaming_pc" );
static const itype_id itype_gpu_rig( "gpu_rig" );
static const itype_id itype_gpu_rig_on( "gpu_rig_on" );
static const itype_id itype_heavy_battery_cell( "heavy_battery_cell" );
static const itype_id itype_inference_coprocessor( "inference_coprocessor" );
static const itype_id itype_integrated_ar( "integrated_ar" );
static const itype_id itype_laptop( "laptop" );
static const itype_id itype_mushroom( "mushroom" );
static const itype_id itype_processor( "processor" );
static const itype_id itype_smart_phone( "smart_phone" );
static const itype_id itype_smart_phone_locked( "smart_phone_locked" );
static const itype_id itype_RAM( "RAM" );
static const itype_id itype_software_hacking( "software_hacking" );
static const itype_id itype_test_ai_machine_big( "test_ai_machine_big" );
static const itype_id itype_test_ai_machine_overflow( "test_ai_machine_overflow" );
static const itype_id itype_test_storage_battery( "test_storage_battery" );
static const itype_id itype_UPS_off( "UPS_off" );

static const quality_id qual_COMPUTE_SPEED( "COMPUTE_SPEED" );
static const quality_id qual_MODEL_MEMORY( "MODEL_MEMORY" );
static const quality_id qual_MODEL_MEMORY_SPILL( "MODEL_MEMORY_SPILL" );

static const morale_type morale_ai_chat( "morale_ai_chat" );
static const morale_type morale_ai_company( "morale_ai_company" );

static const recipe_id recipe_coilgun( "coilgun" );
static const recipe_id recipe_crack( "crack" );
static const recipe_id recipe_electrohack( "electrohack" );
static const recipe_id recipe_prac_ai_chat_companion( "prac_ai_chat_companion" );
static const recipe_id recipe_prac_ai_consult_symptoms( "prac_ai_consult_symptoms" );
static const recipe_id recipe_prac_ai_identify_forage( "prac_ai_identify_forage" );
static const recipe_id recipe_prac_ai_tutoring_chemistry( "prac_ai_tutoring_chemistry" );
static const recipe_id recipe_prac_ai_tutoring_electronics( "prac_ai_tutoring_electronics" );

static const skill_id skill_chemistry( "chemistry" );
static const skill_id skill_electronics( "electronics" );

static const trait_id trait_INFERENCE_COPROCESSOR_HEAT( "INFERENCE_COPROCESSOR_HEAT" );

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

    SECTION( "a laptop runs a compact model but not a midsize one" ) {
        const item laptop( itype_laptop );
        CHECK( ai_models::tokens_per_second( laptop, general ) > 0.0 );
        CHECK( ai_models::tokens_per_second( laptop, workstation ) == 0.0 );
    }
    SECTION( "a flat laptop runs nothing" ) {
        item flat( itype_laptop );
        flat.ammo_set( itype_battery, 0 );
        CHECK( ai_models::best_pace( general, inventory_of( flat ), nullptr ) == 0.0f );
    }
    SECTION( "a gaming computer holds a large model only by overflowing it into system memory" ) {
        const item pc( itype_gaming_pc );
        CHECK( ai_models::tokens_per_second( pc, workstation ) > 0.0 );
        CHECK( ai_models::tokens_per_second( pc, large ) > 0.0 );
        CHECK( ai_models::tokens_per_second( pc, lab ) == 0.0 );
    }
    SECTION( "only a compute node or a GPU rig holds the lab model" ) {
        CHECK( ai_models::tokens_per_second( item( itype_compute_rack_8_on ), lab ) == 0.0 );
        CHECK( ai_models::tokens_per_second( item( itype_compute_node_on ), lab ) > 0.0 );
        CHECK( ai_models::tokens_per_second( item( itype_gpu_rig_on ), lab ) > 0.0 );
    }
}

TEST_CASE( "ai_models_answer_as_fast_as_their_machines_memory_allows", "[ai_model]" )
{
    const item pocket( itype_ai_model_pocket );
    const item workstation( itype_ai_model_workstation );
    const item large( itype_ai_model_large );
    const item frontier( itype_ai_model_frontier );
    const item rack( itype_compute_rack_8_on );
    // 70% of bandwidth over the memory read for each token
    CHECK( ai_models::tokens_per_second( item( itype_smart_phone ),
                                         pocket ) == Approx( 0.7 * 77 / 2 ) );
    CHECK( ai_models::tokens_per_second( rack, workstation ) == Approx( 0.7 * 200 / 18 ) );
    // Half of a large model overflows a gaming computer's graphics card into system memory
    CHECK( ai_models::tokens_per_second( item( itype_gaming_pc ), large ) ==
           Approx( 0.7 / ( 3 * ( 0.5 / 1792 + 0.5 / 90 ) ) ) );
    // Only a few of the large model's experts work on each token, so it outruns a smaller dense one
    CHECK( ai_models::tokens_per_second( rack, large ) > ai_models::tokens_per_second( rack,
            workstation ) );
    // Full pace at 50 tokens a second
    CHECK( ai_models::pace( 25.0 ) == Approx( 0.5f ) );
    CHECK( ai_models::pace( 500.0 ) == Approx( 1.0f ) );
    // A GPU rig runs a frontier model at under half pace; a compute node at full pace
    const float rig = ai_models::pace( ai_models::tokens_per_second( item( itype_gpu_rig_on ),
                                       frontier ) );
    CHECK( rig > 0.0f );
    CHECK( rig < 0.5f );
    CHECK( ai_models::pace( ai_models::tokens_per_second( item( itype_compute_node_on ),
                            frontier ) ) == Approx( 1.0f ) );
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
    // The unfiltered model does, on a machine fast enough to keep up: 1 / ( 0.85 + 0.15 / 1.6 )
    const inventory unfiltered = inventory_of( machine_with( itype_test_ai_machine_big, {
        itype_ai_model_unfiltered
    } ) );
    CHECK( ai_models::assist_multiplier( *recipe_coilgun, unfiltered, you ) ==
           Approx( 1.0f / ( 0.85f + 0.15f / 1.6f ) ) );
    // On a laptop rack it manages only a fraction of full pace, and gives that share of its help
    const float rack_pace = ai_models::pace( ai_models::tokens_per_second(
                                item( itype_compute_rack_8_on ), item( itype_ai_model_unfiltered ) ) );
    REQUIRE( rack_pace < 1.0f );
    const inventory on_rack = inventory_of( machine_with( itype_compute_rack_8_on, {
        itype_ai_model_unfiltered
    } ) );
    CHECK( ai_models::assist_multiplier( *recipe_coilgun, on_rack, you ) ==
           Approx( 1.0f / ( 0.85f + 0.15f / ( 1.0f + 0.6f * rack_pace ) ) ) );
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

TEST_CASE( "ai_tutoring_slows_on_a_machine_too_slow_to_keep_up", "[ai_model]" )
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
    // The workstation model fits the graphics card and keeps up; the large model overflows into
    // system memory and manages only about 40 tokens a second
    const item pc( itype_gaming_pc );
    REQUIRE( ai_models::pace( ai_models::tokens_per_second( pc,
                              item( itype_ai_model_workstation ) ) ) == Approx( 1.0f ) );
    const float large_pace = ai_models::pace( ai_models::tokens_per_second( pc,
                             item( itype_ai_model_large ) ) );
    REQUIRE( large_pace < 1.0f );
    const float fast = tutoring_speed( itype_ai_model_workstation );
    REQUIRE( fast > 0.0f );
    CHECK( tutoring_speed( itype_ai_model_large ) == Approx( fast * large_pace ) );
}

TEST_CASE( "ai_consultations_ask_the_most_accurate_listed_model", "[ai_model]" )
{
    clear_avatar();
    const Character &you = get_player_character();
    const recipe &symptoms = *recipe_prac_ai_consult_symptoms;
    const inventory inv = inventory_of( machine_with( itype_compute_rack_8_on, {
        itype_ai_model_general, itype_ai_model_triage, itype_ai_model_companion
    } ) );
    // The triage model is more accurate than the general one, and the companion isn't listed
    const std::pair<const item *, float> best =
        ai_models::best_consultant( symptoms, inv, you );
    REQUIRE( best.first != nullptr );
    CHECK( best.first->typeId() == itype_ai_model_triage );
    // Companion chat lists only the companion
    const std::pair<const item *, float> chat =
        ai_models::best_consultant( *recipe_prac_ai_chat_companion, inv, you );
    REQUIRE( chat.first != nullptr );
    CHECK( chat.first->typeId() == itype_ai_model_companion );
    // Nothing the symptom check lists
    const inventory companion_only = inventory_of( machine_with( itype_compute_rack_8_on, {
        itype_ai_model_companion
    } ) );
    CHECK( ai_models::best_consultant( symptoms, companion_only, you ).first == nullptr );
}

TEST_CASE( "ai_consultations_tell_the_result_which_model_answered", "[ai_model]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    you.i_add( machine_with( itype_test_ai_machine_big, { itype_ai_model_clinical } ) );
    you.invalidate_crafting_inventory();
    // Ill with something the clinical model always catches at 95%... most of the time
    you.add_effect( effect_flu, 1_days );
    item craft( &*recipe_prac_ai_consult_symptoms, 1, item_components(), {} );
    you.complete_craft( craft, std::nullopt );
    const diag_value *model = you.maybe_get_value( "ai_consult_model" );
    REQUIRE( model != nullptr );
    CHECK( model->str() == itype_ai_model_clinical.str() );
    const diag_value *accuracy = you.maybe_get_value( "ai_consult_accuracy" );
    REQUIRE( accuracy != nullptr );
    CHECK( accuracy->dbl() == Approx( 95 ) );
}

TEST_CASE( "ai_consultations_slow_on_a_machine_too_slow_to_keep_up", "[ai_model]" )
{
    const auto consult_speed = []( const itype_id & machine ) {
        clear_avatar();
        clear_map();
        set_time_to_day();
        avatar &you = get_avatar();
        you.i_add( machine_with( machine, { itype_ai_model_unfiltered } ) );
        you.invalidate_crafting_inventory();
        return you.crafting_speed_multiplier( *recipe_prac_ai_consult_symptoms );
    };
    const float fast = consult_speed( itype_test_ai_machine_big );
    REQUIRE( fast > 0.0f );
    const float slow_pace = ai_models::pace( ai_models::tokens_per_second(
                                item( itype_test_ai_machine_overflow ), item( itype_ai_model_unfiltered ) ) );
    REQUIRE( slow_pace < 1.0f );
    CHECK( consult_speed( itype_test_ai_machine_overflow ) == Approx( fast * slow_pace ) );
}

TEST_CASE( "ai_chat_tolerance_weakens_chats_without_making_you_lonelier", "[ai_model]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.clear_morale();
    you.set_value( "ai_consult_accuracy", 60.0 );
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "a first chat gives the full boost and starts a tolerance" ) {
        effect_on_condition_EOC_ai_chat_companion->activate( d );
        CHECK( you.has_morale( morale_ai_chat ) == 5 );
        CHECK( you.get_effect_dur( effect_ai_chat_tolerance ) == 8_hours );
        CHECK( you.has_morale( morale_ai_company ) == 0 );
    }
    SECTION( "full tolerance cuts the boost to a quarter" ) {
        you.add_effect( effect_ai_chat_tolerance, 4_days );
        effect_on_condition_EOC_ai_chat_companion->activate( d );
        // round( 5 * 0.25 )
        CHECK( you.has_morale( morale_ai_chat ) == 1 );
        // Tolerance can't build past four days
        CHECK( you.get_effect_dur( effect_ai_chat_tolerance ) == 4_days );
        CHECK( you.get_effect_int( effect_ai_chat_tolerance ) == 4 );
    }
    SECTION( "chats offset loneliness, less so with tolerance, and never deepen it" ) {
        you.add_effect( effect_social_dissatisfied, 1_days, false, 3 );
        effect_on_condition_EOC_ai_chat_companion->activate( d );
        CHECK( you.has_morale( morale_ai_company ) == 14 );
        you.rem_morale( morale_ai_company );
        you.add_effect( effect_ai_chat_tolerance, 4_days );
        effect_on_condition_EOC_ai_chat_companion->activate( d );
        // round( 14 * 0.25 )
        CHECK( you.has_morale( morale_ai_company ) == 4 );
        CHECK( you.get_effect_int( effect_social_dissatisfied ) == 3 );
    }
}

TEST_CASE( "ai_forage_identification_judges_each_forageable_item", "[ai_model]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_backpack ), false ) );
    item poisonous_mushroom( itype_mushroom );
    poisonous_mushroom.set_flag( flag_HIDDEN_POISON );
    item hallucinogenic_mushroom( itype_mushroom );
    hallucinogenic_mushroom.set_flag( flag_HIDDEN_HALLU );
    item_location poisonous = you.i_add( poisonous_mushroom );
    item_location hallucinogenic = you.i_add( hallucinogenic_mushroom );
    item_location safe = you.i_add( item( itype_carrot_wild ) );
    item_location apple = you.i_add( item( itype_apple ) );
    REQUIRE( poisonous );
    REQUIRE( hallucinogenic );
    REQUIRE( safe );
    REQUIRE( apple );
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "a model that is never wrong gets every verdict right" ) {
        you.set_value( "ai_consult_accuracy", 100.0 );
        effect_on_condition_EOC_ai_identify_forage->activate( d );
        CHECK( poisonous->has_flag( json_flag_AI_JUDGED_POISONOUS ) );
        CHECK( hallucinogenic->has_flag( json_flag_AI_JUDGED_HALLUCINOGENIC ) );
        CHECK( safe->has_flag( json_flag_AI_JUDGED_SAFE ) );
        // Only food that can hide poison or hallucinogens is judged
        CHECK_FALSE( apple->has_flag( json_flag_AI_JUDGED_SAFE ) );

        // Asking a model no more accurate than the last changes nothing
        poisonous->unset_flag( json_flag_AI_JUDGED_POISONOUS );
        poisonous->set_flag( json_flag_AI_JUDGED_SAFE );
        effect_on_condition_EOC_ai_identify_forage->activate( d );
        CHECK( poisonous->has_flag( json_flag_AI_JUDGED_SAFE ) );
        CHECK_FALSE( poisonous->has_flag( json_flag_AI_JUDGED_POISONOUS ) );
    }
    SECTION( "a wrong verdict is one the food could otherwise have got" ) {
        you.set_value( "ai_consult_accuracy", 75.0 );
        // Wild carrots can only be poisonous, so a safe one is wrongly called poisonous
        dialogue wrong_safe( get_talker_for( you ), get_talker_for( safe ) );
        effect_on_condition_EOC_ai_judge_forage_wrong->activate( wrong_safe );
        CHECK( safe->has_flag( json_flag_AI_JUDGED_POISONOUS ) );
        // A poisonous mushroom is wrongly called safe or hallucinogenic, never poisonous
        dialogue wrong_poisonous( get_talker_for( you ), get_talker_for( poisonous ) );
        effect_on_condition_EOC_ai_judge_forage_wrong->activate( wrong_poisonous );
        CHECK_FALSE( poisonous->has_flag( json_flag_AI_JUDGED_POISONOUS ) );
        CHECK( ( poisonous->has_flag( json_flag_AI_JUDGED_SAFE ) ||
                 poisonous->has_flag( json_flag_AI_JUDGED_HALLUCINOGENIC ) ) );
    }
}

TEST_CASE( "ai_forage_identification_needs_a_model_that_reads_images", "[ai_model]" )
{
    const recipe &identify = *recipe_prac_ai_identify_forage;
    int listed = 0;
    for( const std::vector<tool_comp> &alternatives : identify.simple_requirements().get_tools() ) {
        for( const tool_comp &tool : alternatives ) {
            if( tool.type->ai_model ) {
                CAPTURE( tool.type.str() );
                CHECK( tool.type->ai_model->vision );
                listed++;
            }
        }
    }
    CHECK( listed == 3 );
    CHECK( itype_ai_model_vision->ai_model->vision );
    CHECK( itype_ai_model_frontier->ai_model->vision );
    CHECK( itype_ai_model_lab->ai_model->vision );
    CHECK_FALSE( itype_ai_model_general->ai_model->vision );
}

TEST_CASE( "unrestricted_ai_models_and_hacking_software_help_with_hacking", "[ai_model]" )
{
    clear_avatar();
    const Character &you = get_player_character();
    // Filtered models refuse to help
    CHECK( ai_models::hacking_bonus( inventory_of( machine_with( itype_compute_rack_8_on, {
        itype_ai_model_general
    } ) ), you ) == Approx( 0.0f ) );
    CHECK( ai_models::hacking_bonus( inventory_of( machine_with( itype_test_ai_machine_big, {
        itype_ai_model_unfiltered
    } ) ), you ) == Approx( 1.0f ) );
    CHECK( ai_models::hacking_bonus( inventory_of( machine_with( itype_test_ai_machine_big, {
        itype_ai_model_lab
    } ) ), you ) == Approx( 2.0f ) );
    // A model too slow to keep up gives only part of its help
    const float slow_pace = ai_models::pace( ai_models::tokens_per_second(
                                item( itype_test_ai_machine_overflow ), item( itype_ai_model_unfiltered ) ) );
    REQUIRE( slow_pace < 1.0f );
    CHECK( ai_models::hacking_bonus( inventory_of( machine_with( itype_test_ai_machine_overflow, {
        itype_ai_model_unfiltered
    } ) ), you ) == Approx( slow_pace ) );
    // Hacking software helps on its own, and with a model
    CHECK( ai_models::hacking_bonus( inventory_of( machine_with( itype_laptop, {
        itype_software_hacking
    } ) ), you ) == Approx( 1.0f ) );
    inventory both = inventory_of( machine_with( itype_test_ai_machine_big, { itype_ai_model_lab } ) );
    both.add_item( machine_with( itype_laptop, { itype_software_hacking } ) );
    CHECK( ai_models::hacking_bonus( both, you ) == Approx( 3.0f ) );
}

TEST_CASE( "decoding_lab_archives_marks_a_lab_on_the_map", "[ai_model]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    // A lab three overmap tiles away, so there is always one to find
    const tripoint_abs_omt here_omt = you.pos_abs_omt();
    const tripoint_abs_omt lab_omt( here_omt.x() + 3, here_omt.y(), 0 );
    overmap_buffer.ter_set( lab_omt, oter_id( "lab_stairs" ) );
    overmap_buffer.set_seen( lab_omt, om_vision_level::unseen );
    you.set_value( "ai_consult_accuracy", 95.0 );
    dialogue d( get_talker_for( you ), nullptr );
    effect_on_condition_EOC_ai_decode_lab_archives->activate( d );
    const diag_value *site = you.maybe_get_value( "ai_lab_site" );
    REQUIRE( site != nullptr );
    REQUIRE( site->is_tripoint() );
    const tripoint_abs_omt omt = project_to<coords::omt>( site->tripoint() );
    CHECK( rl_dist( omt, here_omt ) <= 3 );
    CHECK( is_ot_match( "lab", overmap_buffer.ter( omt ), ot_match_type::prefix ) );
    CHECK( overmap_buffer.seen_more_than( omt, om_vision_level::unseen ) );
}

TEST_CASE( "decoding_lab_archives_marks_a_microlab_too", "[ai_model]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    // Microlabs lie two levels down
    const tripoint_abs_omt here_omt = you.pos_abs_omt();
    const tripoint_abs_omt microlab_omt( here_omt.x() - 3, here_omt.y(), -2 );
    overmap_buffer.ter_set( microlab_omt, oter_id( "microlab_generic" ) );
    overmap_buffer.set_seen( microlab_omt, om_vision_level::unseen );
    you.set_value( "ai_consult_accuracy", 95.0 );
    dialogue d( get_talker_for( you ), nullptr );
    effect_on_condition_EOC_ai_decode_lab_archives->activate( d );
    const diag_value *site = you.maybe_get_value( "ai_microlab_site" );
    REQUIRE( site != nullptr );
    REQUIRE( site->is_tripoint() );
    const tripoint_abs_omt omt = project_to<coords::omt>( site->tripoint() );
    CHECK( omt.z() == -2 );
    CHECK( is_ot_match( "microlab", overmap_buffer.ter( omt ), ot_match_type::prefix ) );
    CHECK( overmap_buffer.seen_more_than( omt, om_vision_level::unseen ) );
}

TEST_CASE( "ai_work_draws_power_from_the_machine_running_the_model", "[ai_model][power]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_backpack ), false ) );
    const recipe &tutoring = *recipe_prac_ai_tutoring_electronics;

    SECTION( "half an hour of tutoring at 60 W uses 108 kJ of a laptop's battery" ) {
        item_location laptop = you.i_add( machine_with( itype_laptop, { itype_ai_model_general } ) );
        REQUIRE( laptop );
        REQUIRE( laptop->ammo_remaining() == 200 );
        you.invalidate_crafting_inventory();
        CHECK( power_ai_work( you, tutoring, 30_minutes ) );
        CHECK( laptop->ammo_remaining() == 200 - 108 );
    }
    SECTION( "the fastest machine within reach does the work" ) {
        // The model is on the phone, but the laptop runs it faster
        item_location phone = you.i_add( machine_with( itype_smart_phone, { itype_ai_model_general } ) );
        item_location laptop = you.i_add( machine_with( itype_laptop, {} ) );
        REQUIRE( phone );
        REQUIRE( laptop );
        const int phone_charge = phone->ammo_remaining();
        you.invalidate_crafting_inventory();
        CHECK( power_ai_work( you, tutoring, 30_minutes ) );
        CHECK( phone->ammo_remaining() == phone_charge );
        CHECK( laptop->ammo_remaining() == 200 - 108 );
    }
    SECTION( "a faster running rack, which already draws its full power, costs nothing extra" ) {
        item_location phone = you.i_add( machine_with( itype_smart_phone, { itype_ai_model_general } ) );
        REQUIRE( phone );
        const int phone_charge = phone->ammo_remaining();
        you.i_add( machine_with( itype_compute_rack_8_on, {} ) );
        you.invalidate_crafting_inventory();
        CHECK( power_ai_work( you, tutoring, 30_minutes ) );
        CHECK( phone->ammo_remaining() == phone_charge );
    }
    SECTION( "a flat battery stops the work" ) {
        item_location laptop = you.i_add( machine_with( itype_laptop, { itype_ai_model_general } ) );
        REQUIRE( laptop );
        laptop->ammo_set( itype_battery, 10 );
        you.invalidate_crafting_inventory();
        CHECK_FALSE( power_ai_work( you, tutoring, 30_minutes ) );
    }
}

TEST_CASE( "ai_assistance_draws_power_only_for_its_share_of_the_work", "[ai_model][power]" )
{
    clear_avatar();
    const Character &you = get_player_character();
    const inventory inv = inventory_of( machine_with( itype_test_ai_machine_big, {
        itype_ai_model_unfiltered
    } ) );
    const ai_models::ai_job tutoring = ai_models::current_job( *recipe_prac_ai_tutoring_electronics,
                                       inv, you );
    CHECK( tutoring.model != nullptr );
    CHECK( tutoring.duty == Approx( 1.0f ) );
    // The coilgun's 15% computer share, sped up 1.6 times by the unfiltered model
    const ai_models::ai_job assist = ai_models::current_job( *recipe_coilgun, inv, you );
    REQUIRE( assist.model != nullptr );
    CHECK( assist.duty == Approx( ( 0.15f / 1.6f ) / ( 0.85f + 0.15f / 1.6f ) ) );
    // A filtered model refuses the weapon, so nothing runs
    const inventory filtered = inventory_of( machine_with( itype_compute_rack_8_on, {
        itype_ai_model_general
    } ) );
    CHECK( ai_models::current_job( *recipe_coilgun, filtered, you ).model == nullptr );
}

TEST_CASE( "the_gpu_rig_sits_between_the_racks_and_the_lab_compute_node", "[ai_model]" )
{
    const item rig( itype_gpu_rig_on );
    const int fast = rig.get_quality( qual_MODEL_MEMORY, false );
    const int total = fast + rig.get_quality( qual_MODEL_MEMORY_SPILL, false );
    CHECK( fast == 256 );
    CHECK( total == 512 );
    CHECK( rig.get_quality( qual_COMPUTE_SPEED, false ) == 4 );
    // Large models keep up; frontier-scale ones hold only by spilling into system memory
    const auto rig_pace = [&rig]( const itype_id & model ) {
        return ai_models::pace( ai_models::tokens_per_second( rig, item( model ) ) );
    };
    CHECK( rig_pace( itype_ai_model_large ) == Approx( 1.0f ) );
    CHECK( rig_pace( itype_ai_model_frontier ) < 1.0f );
    CHECK( rig_pace( itype_ai_model_lab ) > 0.0f );
    // It answers faster than an 8-laptop rack, and slower than a compute node
    const item workstation( itype_ai_model_workstation );
    CHECK( ai_models::tokens_per_second( rig, workstation ) >
           ai_models::tokens_per_second( item( itype_compute_rack_8_on ), workstation ) );
    CHECK( ai_models::tokens_per_second( rig, workstation ) <
           ai_models::tokens_per_second( item( itype_compute_node_on ), workstation ) );
    // Switched off, it offers nothing
    CHECK( item( itype_gpu_rig ).get_quality( qual_MODEL_MEMORY, false ) <= 0 );
}

TEST_CASE( "a_lab_compute_node_comes_apart_into_a_bounty_of_hardware", "[ai_model]" )
{
    for( const itype_id &node : {
             itype_compute_node, itype_compute_node_uncapped
         } ) {
        CAPTURE( node.str() );
        const recipe &dismantle = recipe_dictionary::get_uncraft( node );
        REQUIRE( dismantle.result() == node );
        int ram = 0;
        int processors = 0;
        const requirement_data parts = dismantle.disassembly_requirements();
        for( const std::vector<item_comp> &alternatives : parts.get_components() ) {
            for( const item_comp &comp : alternatives ) {
                ram += comp.type == itype_RAM ? comp.count : 0;
                processors += comp.type == itype_processor ? comp.count : 0;
            }
        }
        // Enough memory for a GPU rig, but its accelerators are only good for scrap
        CHECK( ram == 32 );
        CHECK( processors == 2 );
    }
}

TEST_CASE( "locked_phones_cannot_run_ai_models", "[ai_model]" )
{
    clear_avatar();
    const Character &you = get_player_character();
    item locked( itype_smart_phone_locked );
    locked.ammo_set( itype_battery );
    locked.force_insert_item( item( itype_ai_model_general ), pocket_type::E_FILE_STORAGE );
    // No memory of its own to run anything on
    CHECK( ai_models::best_pace( item( itype_ai_model_general ), inventory_of( locked ),
                                 &you ) == 0.0f );
    // And a laptop beside it can't reach the model locked inside
    inventory inv = inventory_of( locked );
    inv.add_item( machine_with( itype_laptop, {} ) );
    CHECK( ai_models::runnable_models( inv, you ).empty() );
    CHECK_FALSE( inv.has_tools( itype_ai_model_general, 1 ) );
}

TEST_CASE( "smartphones_can_run_ai_models_off_a_ups", "[ai_model]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_backpack ), false ) );
    item ups( itype_UPS_off );
    item cell( itype_heavy_battery_cell );
    cell.ammo_set( cell.ammo_default() );
    REQUIRE( ups.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );
    you.i_add( ups );
    REQUIRE( units::to_kilojoule( you.available_ups() ) > 0 );
    item phone = machine_with( itype_smart_phone, { itype_ai_model_general } );
    phone.ammo_set( itype_battery, 0 );
    you.i_add( phone );
    you.invalidate_crafting_inventory();
    const inventory &inv = you.crafting_inventory();
    CHECK_FALSE( ai_models::runnable_models( inv, you ).empty() );
    // Recipes that list the model see the same thing
    CHECK( inv.has_tools( itype_ai_model_general, 1 ) );
}

TEST_CASE( "ai_tutoring_reaches_the_recipes_skill_limit", "[ai_model]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    const recipe &tutoring = *recipe_prac_ai_tutoring_chemistry;
    you.i_add( machine_with( itype_test_ai_machine_big, { itype_ai_model_lab } ) );
    you.invalidate_crafting_inventory();
    // The lab model tutors chemistry to 6, which is also the recipe's limit
    REQUIRE( ai_models::tutoring_cap( tutoring, you.crafting_inventory(), you ) == 6 );
    you.set_knowledge_level( skill_chemistry, 5 );
    item craft( &tutoring, 1, item_components(), {} );
    for( int hour = 0; hour < 200; hour++ ) {
        you.craft_skill_gain( craft, 3600 );
    }
    CHECK( you.get_knowledge_level( skill_chemistry ) == 6 );
}

TEST_CASE( "ai_symptom_answers_stay_the_same_for_the_same_model", "[ai_model]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.add_effect( effect_flu, 1_days );
    // Adding the flu processes it once, and its vomiting chance can leave you nauseous,
    // which the model would count as a second symptom.
    you.remove_effect( effect_nausea );
    you.set_value( "ai_consult_accuracy", 60.0 );
    dialogue d( get_talker_for( you ), nullptr );
    const auto findings = [&you]() {
        const diag_value *found = you.maybe_get_value( "ai_findings" );
        return found ? found->dbl() : -1.0;
    };
    // A model that missed the flu misses it again, however often it is asked
    you.set_value( "ai_missed_flu", 60.0 );
    for( int i = 0; i < 20; i++ ) {
        effect_on_condition_EOC_ai_consult_symptoms->activate( d );
        CHECK( findings() == Approx( 0.0 ) );
    }
    // One that caught it catches it again
    you.set_value( "ai_missed_flu", 0.0 );
    you.set_value( "ai_caught_flu", 60.0 );
    for( int i = 0; i < 20; i++ ) {
        effect_on_condition_EOC_ai_consult_symptoms->activate( d );
        CHECK( findings() == Approx( 1.0 ) );
    }
    // Once you're over it, both answers are forgotten
    you.remove_effect( effect_flu );
    effect_on_condition_EOC_ai_consult_symptoms->activate( d );
    CHECK( findings() == Approx( 0.0 ) );
    CHECK( you.maybe_get_value( "ai_caught_flu" )->dbl() == Approx( 0.0 ) );
    CHECK( you.maybe_get_value( "ai_missed_flu" )->dbl() == Approx( 0.0 ) );
}

TEST_CASE( "inference_coprocessors_need_the_ar_system_and_replace_each_other",
           "[ai_model][bionics]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    const item basic( itype_bio_inference_coprocessor );
    const item military( itype_bio_inference_coprocessor_mil );
    // Without the AR system for a display and storage, neither installs
    CHECK_FALSE( you.is_installable( &basic, true ).success() );
    CHECK_FALSE( you.is_installable( &military, true ).success() );
    you.add_bionic( bio_ar );
    CHECK( you.is_installable( &basic, true ).success() );
    CHECK( you.is_installable( &military, true ).success() );
    // The military one replaces the civilian one in one operation, so they can't both be installed
    CHECK( bio_inference_coprocessor_mil->upgraded_bionic == bio_inference_coprocessor );
    you.add_bionic( bio_inference_coprocessor_mil );
    CHECK_FALSE( you.is_installable( &basic, true ).success() );
}

// Installs the AR system and a coprocessor of @p coprocessor in @p you, charged, with @p model on
// the AR system's storage. @return the coprocessor.
static bionic &install_coprocessor( avatar &you, const bionic_id &coprocessor,
                                    const itype_id &model )
{
    you.add_bionic( bio_power_storage );
    you.add_bionic( bio_ar );
    you.add_bionic( coprocessor );
    bionic &installed = you.bionic_at_index( you.get_bionics().size() - 1 );
    REQUIRE( installed.id == coprocessor );
    you.set_power_level( you.get_max_power_level() );
    item *ar = nullptr;
    you.visit_items( [&ar]( item * it, item * ) {
        if( it->typeId() == itype_integrated_ar ) {
            ar = it;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    REQUIRE( ar != nullptr );
    REQUIRE( ar->put_in( item( model ), pocket_type::E_FILE_STORAGE ).success() );
    you.invalidate_crafting_inventory();
    return installed;
}

TEST_CASE( "an_active_inference_coprocessor_runs_models_inside_you", "[ai_model][bionics]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();

    SECTION( "the civilian coprocessor runs a general model off the AR system" ) {
        bionic &coprocessor = install_coprocessor( you, bio_inference_coprocessor,
                              itype_ai_model_general );
        // Switched off, nothing can run the model
        CHECK( ai_models::runnable_models( you.crafting_inventory(), you ).empty() );
        REQUIRE( you.activate_bionic( coprocessor ) );
        you.invalidate_crafting_inventory();
        const std::vector<std::pair<const item *, float>> models = ai_models::runnable_models(
                    you.crafting_inventory(), you );
        REQUIRE( models.size() == 1 );
        // 16 GB at 120 GB/s: about 17 tokens a second for a 5 GB model
        CHECK( models.front().second == Approx( ai_models::pace( 0.7 * 120 / 5 ) ) );
        // Its own power draw covers the work
        CHECK( power_ai_work( you, *recipe_prac_ai_tutoring_electronics, 30_minutes ) );
    }
    SECTION( "only the military coprocessor holds a midsize model, and it runs warm" ) {
        bionic &coprocessor = install_coprocessor( you, bio_inference_coprocessor_mil,
                              itype_ai_model_workstation );
        REQUIRE( you.activate_bionic( coprocessor ) );
        you.recalculate_enchantment_cache();
        you.invalidate_crafting_inventory();
        CHECK( ai_models::runnable_models( you.crafting_inventory(), you ).size() == 1 );
        CHECK( you.has_trait( trait_INFERENCE_COPROCESSOR_HEAT ) );
        CHECK( ai_models::tokens_per_second( item( itype_inference_coprocessor ),
                                             item( itype_ai_model_workstation ) ) == 0.0 );
    }
}
