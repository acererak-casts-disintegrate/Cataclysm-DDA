#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "calendar.h"
#include "cata_catch.h"
#include "item.h"
#include "item_factory.h"
#include "item_group.h"
#include "itype.h"
#include "type_id.h"
#include "units.h"
#include "visitable.h"

static const itype_id itype_ai_model_frontier( "ai_model_frontier" );
static const itype_id itype_ai_model_lab( "ai_model_lab" );
static const itype_id itype_compute_node_on( "compute_node_on" );
static const itype_id itype_compute_rack_4_on( "compute_rack_4_on" );
static const itype_id itype_compute_rack_8_on( "compute_rack_8_on" );
static const itype_id itype_gaming_pc( "gaming_pc" );
static const itype_id itype_laptop( "laptop" );
static const itype_id itype_office_pc( "office_pc" );
static const itype_id itype_smart_phone( "smart_phone" );

static const item_group_id Item_spawn_data_compute_node_files( "compute_node_files" );

static const quality_id qual_MODEL_BANDWIDTH( "MODEL_BANDWIDTH" );
static const quality_id qual_MODEL_BANDWIDTH_SPILL( "MODEL_BANDWIDTH_SPILL" );
static const quality_id qual_MODEL_MEMORY( "MODEL_MEMORY" );
static const quality_id qual_MODEL_MEMORY_SPILL( "MODEL_MEMORY_SPILL" );

static const std::vector<std::string> model_ids = {
    "ai_model_pocket", "ai_model_general", "ai_model_workstation", "ai_model_large",
    "ai_model_frontier", "ai_model_triage", "ai_model_clinical", "ai_model_repair",
    "ai_model_coding", "ai_model_field", "ai_model_lab", "ai_model_vision",
    "ai_model_companion", "ai_model_unfiltered"
};

TEST_CASE( "ai_models_are_copiable_software_files", "[ai_model]" )
{
    for( const std::string &id : model_ids ) {
        CAPTURE( id );
        const item model{ itype_id( id ) };
        CHECK( model.is_software() );
        CHECK( model.is_ecopiable() );
        CHECK( model.is_estorable() );
        CHECK( ( model.ememory_size() >= 1_GB ) );
    }
}

// Spawns a loot group many times and checks no storage device in it holds more than it can.
static void check_no_overfull_devices( const item_group_id &group )
{
    CAPTURE( group.str() );
    for( int i = 0; i < 200; i++ ) {
        for( const item &spawned : item_group::items_from( group, calendar::turn ) ) {
            spawned.visit_items( [&spawned]( const item * it, const item * ) {
                if( it->is_estorage() ) {
                    INFO( it->tname() << " in " << spawned.tname() );
                    CHECK( ( it->occupied_ememory() <= it->total_ememory() ) );
                }
                return VisitResponse::NEXT;
            } );
        }
    }
}

TEST_CASE( "ai_models_spawn_only_on_devices_with_room_for_them", "[ai_model]" )
{
    for( const char *group : {
             "SUS_office_desk", "science", "hospital_lab", "mechanics", "army_personal_locker",
             "electronics", "consumer_electronics", "elecsto_pcs", "home_gaming_pc", "compute_node_files",
             "efiles_software", "ID_supplies", "tools_robotics", "ai_model_hoard", "lab_ai_archive"
         } ) {
        check_no_overfull_devices( item_group_id( group ) );
    }
}

TEST_CASE( "the_lab_compute_node_ships_with_the_lab_model", "[ai_model]" )
{
    // Frontier-scale, so only a lab compute node can run it
    CHECK( ( item( itype_ai_model_lab ).ememory_size() == item(
                 itype_ai_model_frontier ).ememory_size() ) );
    CHECK( item_group::group_contains_item( Item_spawn_data_compute_node_files, itype_ai_model_lab ) );
    CHECK( item_group::group_contains_item( Item_spawn_data_compute_node_files,
                                            itype_ai_model_frontier ) );
}

TEST_CASE( "machines_have_model_memory", "[ai_model]" )
{
    const std::vector<std::pair<itype_id, std::pair<int, int>>> machines = {
        { itype_smart_phone, { 8, 0 } },
        { itype_laptop, { 16, 0 } },
        { itype_office_pc, { 16, 0 } },
        { itype_gaming_pc, { 32, 64 } },
        { itype_compute_rack_4_on, { 64, 0 } },
        { itype_compute_rack_8_on, { 128, 0 } },
        { itype_compute_node_on, { 640, 2000 } }
    };
    for( const std::pair<itype_id, std::pair<int, int>> &machine : machines ) {
        CAPTURE( machine.first.str() );
        const item it( machine.first );
        CHECK( it.get_quality( qual_MODEL_MEMORY, false ) == machine.second.first );
        CHECK( std::max( 0, it.get_quality( qual_MODEL_MEMORY_SPILL, false ) ) == machine.second.second );
    }
}

TEST_CASE( "frontier_models_turn_up_outside_lab_compute_nodes", "[ai_model]" )
{
    // So a GPU rig has something big to run without first finding a node
    for( const char *group : {
             "lab_ai_models", "lab_ai_archive", "ai_model_hoard", "gaming_pc_efiles"
         } ) {
        CAPTURE( group );
        CHECK( item_group::group_contains_item( item_group_id( group ), itype_ai_model_frontier ) );
    }
}

TEST_CASE( "every_machine_with_model_memory_has_a_bandwidth_for_it", "[ai_model]" )
{
    for( const itype *type : item_controller->all() ) {
        const auto level = [type]( const quality_id & qual ) {
            const auto iter = type->qualities.find( qual );
            return iter == type->qualities.end() ? 0 : iter->second;
        };
        if( level( qual_MODEL_MEMORY ) <= 0 ) {
            continue;
        }
        CAPTURE( type->get_id().str() );
        CHECK( level( qual_MODEL_BANDWIDTH ) > 0 );
        if( level( qual_MODEL_MEMORY_SPILL ) > 0 ) {
            CHECK( level( qual_MODEL_BANDWIDTH_SPILL ) > 0 );
        }
    }
}
