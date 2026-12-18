#include <memory>
#include <string>

#include "cata_catch.h"
#include "worldfactory.h"

TEST_CASE( "world_create_timestamp" )
{
    std::unique_ptr<WORLD> world = std::make_unique<WORLD>();
    REQUIRE( world->create_timestamp() );
    INFO( world->timestamp );
    CHECK( world->timestamp.size() + 1 == sizeof( "yyyymmddHHMMSS123456789" ) );
    for( const char ch : world->timestamp ) {
        CHECK( ch >= '0' );
        CHECK( ch <= '9' );
    }
}

// A crash during a save can leave a temporary file next to the save.  Only real save files may
// be listed, or the character shows up twice on the load screen.  Compressed worlds (the 0.I
// default) store "<name>.sav.zzip", so matching on an exact ".sav" extension would hide them.
// Ported from Cataclysm-BN 7a3dde3 by scarf005, adapted for compressed saves.
TEST_CASE( "character_save_filenames_skip_temporary_files", "[world][save]" )
{
    CHECK( is_character_save_filename( "#U3Vydml2b3I=.sav" ) );
    CHECK( is_character_save_filename( "#U3Vydml2b3I=.sav.zzip" ) );
    CHECK_FALSE( is_character_save_filename( "#U3Vydml2b3I=.sav.12345.temp" ) );
    CHECK_FALSE( is_character_save_filename( "#U3Vydml2b3I=.sav.zzip.tmp" ) );
    CHECK_FALSE( is_character_save_filename( "master.gsav" ) );
    CHECK_FALSE( is_character_save_filename( ".sav" ) );
    CHECK_FALSE( is_character_save_filename( ".sav.zzip" ) );
}
