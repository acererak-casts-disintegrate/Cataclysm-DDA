#include <optional>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "craft_command.h"
#include "crafting.h"
#include "item.h"
#include "item_components.h"
#include "map.h"
#include "map_helpers.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "recipe.h"
#include "ret_val.h"
#include "type_id.h"
#include "units.h"

static const itype_id itype_compute_rack_4( "compute_rack_4" );
static const itype_id itype_compute_rack_8( "compute_rack_8" );
static const itype_id itype_laptop( "laptop" );
static const itype_id itype_manual_electronics( "manual_electronics" );
static const itype_id itype_portable_hard_drive( "portable_hard_drive" );
static const itype_id itype_software_hacking( "software_hacking" );
static const itype_id itype_software_medical( "software_medical" );
static const itype_id itype_test_efile_huge( "test_efile_huge" );
static const itype_id itype_usb_drive( "usb_drive" );
static const itype_id itype_usb_drive_older( "usb_drive_older" );

static const recipe_id recipe_compute_rack_4( "compute_rack_4" );
static const recipe_id recipe_compute_rack_8_from_racks( "compute_rack_8_from_racks" );
static const recipe_id recipe_portable_hard_drive_test_efile_merge(
    "portable_hard_drive_test_efile_merge" );
static const recipe_id recipe_scrap_test_efile_consume( "scrap_test_efile_consume" );
static const recipe_id recipe_usb_drive_older_test_efile_merge_overflow(
    "usb_drive_older_test_efile_merge_overflow" );

static item device_with_files( const itype_id &device_type, const std::vector<itype_id> &files )
{
    item device( device_type );
    for( const itype_id &file : files ) {
        REQUIRE( device.put_in( item( file ), pocket_type::E_FILE_STORAGE ).success() );
    }
    return device;
}

static int count_efiles_of( const item &device, const itype_id &file )
{
    int count = 0;
    for( const item *efile : device.efiles() ) {
        if( efile->typeId() == file ) {
            count++;
        }
    }
    return count;
}

static std::vector<const item *> items_on_tile( map &m, const tripoint_bub_ms &p,
        const itype_id &type )
{
    std::vector<const item *> found;
    for( const item &it : m.i_at( p ) ) {
        if( it.typeId() == type ) {
            found.push_back( &it );
        }
    }
    return found;
}

static Character &setup_crafter()
{
    clear_avatar();
    clear_map();
    Character &c = get_player_character();
    c.get_learned_recipes();
    map &m = get_map();
    m.i_clear( c.pos_bub() );
    return c;
}

// Completes a craft of @p rec built directly from @p used, skipping tools and requirements.
static void complete_craft_from( Character &c, const recipe_id &rec, item_components used )
{
    item craft( &*rec, 1, used, {} );
    REQUIRE( craft.is_craft() );
    c.complete_craft( craft, c.pos_bub() );
}

TEST_CASE( "merge_efiles_moves_laptop_files_into_compute_rack", "[crafting][efile]" )
{
    Character &c = setup_crafter();
    map &m = get_map();

    item_components used;
    item with_book = device_with_files( itype_laptop, { itype_manual_electronics } );
    item with_software = device_with_files( itype_laptop, { itype_software_hacking, itype_manual_electronics } );
    item blank_a( itype_laptop );
    item blank_b( itype_laptop );
    used.add( with_book );
    used.add( with_software );
    used.add( blank_a );
    used.add( blank_b );

    complete_craft_from( c, recipe_compute_rack_4, used );

    const std::vector<const item *> racks = items_on_tile( m, c.pos_bub(), itype_compute_rack_4 );
    REQUIRE( racks.size() == 1 );
    const item &rack = *racks.front();
    THEN( "the rack holds every file, with the duplicate e-book stored once" ) {
        CHECK( count_efiles_of( rack, itype_manual_electronics ) == 1 );
        CHECK( count_efiles_of( rack, itype_software_hacking ) == 1 );
        CHECK( rack.efiles().size() == 2 );
    }
    THEN( "the laptops kept for disassembly no longer hold the files" ) {
        REQUIRE( !rack.components.empty() );
        for( const std::pair<const itype_id, std::vector<item>> &of_type : rack.components ) {
            for( const item &component : of_type.second ) {
                CHECK( component.efiles().empty() );
            }
        }
    }
}

TEST_CASE( "merge_efiles_joins_the_files_of_two_compute_racks", "[crafting][efile]" )
{
    Character &c = setup_crafter();
    map &m = get_map();

    item_components used;
    item rack_a = device_with_files( itype_compute_rack_4, { itype_software_hacking } );
    item rack_b = device_with_files( itype_compute_rack_4, { itype_software_medical } );
    used.add( rack_a );
    used.add( rack_b );

    complete_craft_from( c, recipe_compute_rack_8_from_racks, used );

    const std::vector<const item *> racks = items_on_tile( m, c.pos_bub(), itype_compute_rack_8 );
    REQUIRE( racks.size() == 1 );
    CHECK( count_efiles_of( *racks.front(), itype_software_hacking ) == 1 );
    CHECK( count_efiles_of( *racks.front(), itype_software_medical ) == 1 );
    CHECK( ( racks.front()->total_ememory() == 8_TB ) );
}

TEST_CASE( "move_efiles_onto_leaves_files_that_do_not_fit", "[crafting][efile]" )
{
    item target( itype_usb_drive_older );
    item_components sources;
    item drive = device_with_files( itype_usb_drive, { itype_test_efile_huge, itype_software_hacking } );
    sources.add( drive );

    CHECK( move_efiles_onto( target, sources ) == 1 );
    CHECK( count_efiles_of( target, itype_software_hacking ) == 1 );
    CHECK( count_efiles_of( target, itype_test_efile_huge ) == 0 );
    const item &source = sources.only_item();
    CHECK( count_efiles_of( source, itype_test_efile_huge ) == 1 );
    CHECK( count_efiles_of( source, itype_software_hacking ) == 0 );
}

TEST_CASE( "crafting_uses_up_e-devices_without_files_first", "[crafting][efile]" )
{
    Character &c = setup_crafter();
    map &m = get_map();
    const recipe &rec = *recipe_scrap_test_efile_consume;

    m.add_item( c.pos_bub(), device_with_files( itype_usb_drive, { itype_software_hacking } ) );

    SECTION( "a blank drive is used and the drive holding files is left alone" ) {
        m.add_item( c.pos_bub(), item( itype_usb_drive ) );
        craft_command cmd( &rec, 1, false, &c, c.pos_bub() );
        cmd.execute( true );
        const item craft = cmd.create_in_progress_craft();
        REQUIRE( craft.is_craft() );
        const std::vector<const item *> left = items_on_tile( m, c.pos_bub(), itype_usb_drive );
        REQUIRE( left.size() == 1 );
        CHECK( count_efiles_of( *left.front(), itype_software_hacking ) == 1 );
    }

    SECTION( "only a drive holding files is available, so the player is warned" ) {
        craft_command cmd( &rec, 1, false, &c, c.pos_bub() );
        cmd.execute( true );
        // Prompts answer "no" in test mode, cancelling the craft
        const item craft = cmd.create_in_progress_craft();
        CHECK( craft.is_null() );
        const std::vector<const item *> left = items_on_tile( m, c.pos_bub(), itype_usb_drive );
        REQUIRE( left.size() == 1 );
        CHECK( count_efiles_of( *left.front(), itype_software_hacking ) == 1 );
    }
}

TEST_CASE( "merge_efiles_crafts_only_warn_when_files_may_not_fit", "[crafting][efile]" )
{
    Character &c = setup_crafter();
    map &m = get_map();

    SECTION( "files that fit are merged without a warning" ) {
        m.add_item( c.pos_bub(), device_with_files( itype_usb_drive, { itype_software_hacking } ) );
        m.add_item( c.pos_bub(), device_with_files( itype_usb_drive, { itype_manual_electronics } ) );
        craft_command cmd( &*recipe_portable_hard_drive_test_efile_merge, 1, false, &c, c.pos_bub() );
        cmd.execute( true );
        item craft = cmd.create_in_progress_craft();
        REQUIRE( craft.is_craft() );
        CHECK( items_on_tile( m, c.pos_bub(), itype_usb_drive ).empty() );

        c.complete_craft( craft, c.pos_bub() );
        const std::vector<const item *> drives = items_on_tile( m, c.pos_bub(),
                itype_portable_hard_drive );
        REQUIRE( drives.size() == 1 );
        CHECK( count_efiles_of( *drives.front(), itype_software_hacking ) == 1 );
        CHECK( count_efiles_of( *drives.front(), itype_manual_electronics ) == 1 );
    }

    SECTION( "files too large for the result trigger a warning" ) {
        m.add_item( c.pos_bub(), device_with_files( itype_usb_drive, { itype_test_efile_huge } ) );
        craft_command cmd( &*recipe_usb_drive_older_test_efile_merge_overflow, 1, false, &c,
                           c.pos_bub() );
        cmd.execute( true );
        // Prompts answer "no" in test mode, cancelling the craft
        CHECK( cmd.create_in_progress_craft().is_null() );
        CHECK( items_on_tile( m, c.pos_bub(), itype_usb_drive ).size() == 1 );
    }
}
