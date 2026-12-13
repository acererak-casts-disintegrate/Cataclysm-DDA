#include <list>

#include "avatar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "item.h"
#include "map.h"
#include "map_helpers.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "ret_val.h"
#include "type_id.h"

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_rock( "rock" );

// Removing worn items used to spill their contents onto the wearer while the
// caller also dropped a copy of the item, contents and all, so gear pushed off
// by a mutation or a removed CBM duplicated what it held (upstream #88854).
// Contents must now stay inside the removed item.
TEST_CASE( "removed_worn_items_keep_their_contents", "[character][worn]" )
{
    clear_map();
    clear_avatar();
    avatar &you = get_avatar();
    map &here = get_map();

    item backpack( itype_backpack );
    REQUIRE( backpack.put_in( item( itype_rock ), pocket_type::CONTAINER ).success() );
    REQUIRE( you.wear_item( backpack, false ) );
    REQUIRE( you.has_amount( itype_rock, 1 ) );

    std::list<item> removed = you.remove_worn_items_with( []( const item & it ) {
        return it.typeId() == itype_backpack;
    } );

    REQUIRE( removed.size() == 1 );
    CHECK( removed.front().all_items_top( pocket_type::CONTAINER ).size() == 1 );
    CHECK_FALSE( you.has_amount( itype_rock, 1 ) );
    CHECK( here.i_at( you.pos_bub() ).empty() );
}
