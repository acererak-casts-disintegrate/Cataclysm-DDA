#include <cmath>
#include <optional>
#include <vector>

#include "avatar.h"
#include "avatar_action.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "coordinates.h"
#include "event.h"
#include "event_bus.h"
#include "event_subscriber.h"
#include "flag.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "map.h"
#include "map_helpers.h"
#include "melee.h"
#include "monster.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "type_id.h"

static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );
static const gun_mode_id gun_mode_MULTI( "MULTI" );

static const itype_id itype_shot_00( "shot_00" );
static const itype_id itype_shot_slug( "shot_slug" );
static const itype_id itype_shothammer( "shothammer" );
static const itype_id itype_shothammer_heavy( "shothammer_heavy" );
static const itype_id itype_shotmaul( "shotmaul" );

static const skill_id skill_bashing( "bashing" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_shotgun( "shotgun" );

namespace
{
// Counts shells that actually hit a monster: the event fires only for creatures struck
struct ranged_hit_counter : public event_subscriber {
    using event_subscriber::notify;
    void notify( const cata::event &e ) override {
        if( e.type() == event_type::character_ranged_attacks_monster ) {
            ++hits;
        }
    }
    int hits = 0;
};
} // namespace

static Character &ready_wielder( int strength )
{
    clear_map();
    clear_avatar();
    Character &you = get_avatar();
    you.str_max = strength;
    you.dex_max = 10;
    you.per_max = 10;
    you.reset_stats();
    you.set_skill_level( skill_melee, 10 );
    you.set_skill_level( skill_bashing, 10 );
    you.set_skill_level( skill_gun, 10 );
    you.set_skill_level( skill_shotgun, 10 );
    you.set_stamina( you.get_stamina_max() );
    return you;
}

// Shells are loaded in order, so the last one listed sits at the front and fires first
static item &wield_loaded( Character &you, const itype_id &hammer_id,
                           const std::vector<itype_id> &shells )
{
    item hammer( hammer_id );
    for( const itype_id &shell : shells ) {
        REQUIRE( hammer.put_in( item( shell, calendar::turn, 1 ), pocket_type::MAGAZINE ).success() );
    }
    you.remove_weapon();
    REQUIRE( you.wield( hammer ) );
    item_location wielded = you.get_wielded_item();
    REQUIRE( wielded );
    return *wielded;
}

static const melee_discharge_actor &discharge_actor( const item &hammer )
{
    const use_function *use = hammer.type->get_use( "melee_discharge" );
    REQUIRE( use != nullptr );
    const melee_discharge_actor *actor = dynamic_cast<const melee_discharge_actor *>
                                         ( use->get_actor_ptr() );
    REQUIRE( actor != nullptr );
    return *actor;
}

static int spent_hulls( const item &hammer )
{
    int hulls = 0;
    for( const item *contained : hammer.all_items_top( pocket_type::MAGAZINE ) ) {
        if( contained->has_flag( flag_CASING ) ) {
            hulls += contained->count();
        }
    }
    return hulls;
}

static monster &sturdy_zombie_next_to( const Character &you )
{
    monster &zed = spawn_test_monster( "mon_zombie", you.pos_bub() + tripoint_rel_ms( 1, 0, 0 ) );
    zed.set_hp( 100000 );
    return zed;
}

TEST_CASE( "shothammer_volley_lands_every_shell_as_a_contact_shot", "[shothammer][ranged]" )
{
    struct volley_case {
        itype_id hammer;
        int shells;
        int strength;
    };
    const std::vector<volley_case> cases = {
        { itype_shothammer, 2, 8 },
        { itype_shothammer_heavy, 4, 16 },
        { itype_shotmaul, 7, 23 },
    };
    for( const volley_case &vc : cases ) {
        CAPTURE( vc.hammer.str() );
        Character &you = ready_wielder( vc.strength );
        item &hammer = wield_loaded( you, vc.hammer,
                                     std::vector<itype_id>( vc.shells, itype_shot_00 ) );
        REQUIRE( hammer.gun_set_mode( gun_mode_MULTI ) );
        monster &zed = sturdy_zombie_next_to( you );

        ranged_hit_counter counter;
        get_event_bus().subscribe( &counter );
        const int fired = discharge_actor( hammer ).discharge( you, get_map(), hammer, zed.pos_bub() );

        CHECK( fired == vc.shells );
        // Recoil is cleared before every shell, so even the last one lands
        CHECK( counter.hits == vc.shells );
        CHECK( hammer.ammo_remaining() == 0 );
        // Spent hulls stay in the chambers until the next reload
        CHECK( spent_hulls( hammer ) == vc.shells );
    }
}

TEST_CASE( "shothammer_one_barrel_mode_fires_the_last_shell_loaded", "[shothammer][ranged]" )
{
    Character &you = ready_wielder( 12 );
    item &hammer = wield_loaded( you, itype_shothammer, { itype_shot_00, itype_shot_slug } );
    REQUIRE( hammer.gun_set_mode( gun_mode_DEFAULT ) );
    REQUIRE( hammer.ammo_current() == itype_shot_slug );
    monster &zed = sturdy_zombie_next_to( you );

    CHECK( discharge_actor( hammer ).discharge( you, get_map(), hammer, zed.pos_bub() ) == 1 );
    CHECK( hammer.ammo_remaining() == 1 );
    CHECK( hammer.ammo_current() == itype_shot_00 );
}

TEST_CASE( "shotmaul_volley_costs_one_trigger_pull_and_recoil_stamina", "[shothammer][ranged]" )
{
    const auto volley_moves = []( int shells ) {
        Character &you = ready_wielder( 23 );
        item &maul = wield_loaded( you, itype_shotmaul,
                                   std::vector<itype_id>( shells, itype_shot_00 ) );
        REQUIRE( maul.gun_set_mode( gun_mode_MULTI ) );
        monster &zed = sturdy_zombie_next_to( you );
        you.set_moves( 0 );
        REQUIRE( discharge_actor( maul ).discharge( you, get_map(), maul, zed.pos_bub() ) == shells );
        return -you.get_moves();
    };
    const int one_shell = volley_moves( 1 );
    CHECK( one_shell > 0 );
    CHECK( volley_moves( 7 ) == one_shell );

    Character &you = ready_wielder( 23 );
    item &maul = wield_loaded( you, itype_shotmaul,
                               std::vector<itype_id>( 7, itype_shot_slug ) );
    REQUIRE( maul.gun_set_mode( gun_mode_MULTI ) );
    const melee_discharge_actor &actor = discharge_actor( maul );
    const double impulse = 7 * melee_discharge_actor::shell_impulse( *item::find_type(
                               itype_shot_slug ) );
    // 7 slugs carry 106.7 N*s; into 15 kg that is 379.7 J, times 100 / strength 23
    const int expected = actor.volley_stamina_cost( you, maul, impulse );
    CHECK( impulse == Approx( 106.7276 ).epsilon( 0.0001 ) );
    CHECK( expected == 1651 );

    monster &zed = sturdy_zombie_next_to( you );
    const int stamina_before = you.get_stamina();
    REQUIRE( actor.discharge( you, get_map(), maul, zed.pos_bub() ) == 7 );
    CHECK( stamina_before - you.get_stamina() == Approx( expected * you.get_arms_stam_mult() ).margin(
               1 ) );
}

TEST_CASE( "shothammer_fires_only_when_the_blow_lands", "[shothammer][melee]" )
{
    Character &you = ready_wielder( 12 );
    // Untrained, so some swings miss
    you.set_skill_level( skill_melee, 0 );
    you.set_skill_level( skill_bashing, 0 );
    int hits = 0;
    int misses = 0;
    for( int attempt = 0; attempt < 200 && ( hits == 0 || misses == 0 ); ++attempt ) {
        clear_creatures();
        item &hammer = wield_loaded( you, itype_shothammer, { itype_shot_00, itype_shot_00 } );
        REQUIRE( hammer.gun_set_mode( gun_mode_MULTI ) );
        monster &zed = sturdy_zombie_next_to( you );
        you.set_moves( 100 );
        you.set_stamina( you.get_stamina_max() );
        const int hits_before = melee::melee_stats.hit_count;
        const std::optional<int> fired = discharge_actor( hammer ).strike( you, get_map(), hammer,
                                         zed );
        REQUIRE( fired.has_value() );
        if( melee::melee_stats.hit_count > hits_before ) {
            ++hits;
            CHECK( *fired == 2 );
            CHECK( hammer.ammo_remaining() == 0 );
        } else {
            ++misses;
            CHECK( *fired == 0 );
            CHECK( hammer.ammo_remaining() == 2 );
        }
    }
    CHECK( hits > 0 );
    CHECK( misses > 0 );
}

TEST_CASE( "shothammer_still_fires_when_the_blow_kills", "[shothammer][melee]" )
{
    Character &you = ready_wielder( 12 );
    bool killed = false;
    for( int attempt = 0; attempt < 50 && !killed; ++attempt ) {
        clear_creatures();
        item &hammer = wield_loaded( you, itype_shothammer, { itype_shot_00, itype_shot_00 } );
        REQUIRE( hammer.gun_set_mode( gun_mode_MULTI ) );
        monster &zed = spawn_test_monster( "mon_zombie", you.pos_bub() + tripoint_rel_ms( 1, 0, 0 ) );
        zed.set_hp( 1 );
        you.set_moves( 100 );
        const int hits_before = melee::melee_stats.hit_count;
        const std::optional<int> fired = discharge_actor( hammer ).strike( you, get_map(), hammer,
                                         zed );
        REQUIRE( fired.has_value() );
        if( melee::melee_stats.hit_count > hits_before ) {
            killed = true;
            CHECK( zed.is_dead() );
            CHECK( *fired == 2 );
            CHECK( hammer.ammo_remaining() == 0 );
        }
    }
    CHECK( killed );
}

TEST_CASE( "shothammer_discharge_needs_strength_and_shells", "[shothammer]" )
{
    Character &you = ready_wielder( 22 );
    item &maul = wield_loaded( you, itype_shotmaul, { itype_shot_00 } );
    const melee_discharge_actor &actor = discharge_actor( maul );
    CHECK_FALSE( actor.can_discharge( you, maul ).success() );

    you.str_max = 23;
    you.reset_stats();
    CHECK( actor.can_discharge( you, maul ).success() );

    item &empty = wield_loaded( you, itype_shotmaul, {} );
    CHECK_FALSE( actor.can_discharge( you, empty ).success() );
}

TEST_CASE( "shothammers_cannot_be_fired_normally", "[shothammer][ranged]" )
{
    ready_wielder( 23 );
    avatar &u = get_avatar();
    item &maul = wield_loaded( u, itype_shotmaul, std::vector<itype_id>( 7, itype_shot_00 ) );
    avatar_action::fire_wielded_weapon( u );
    CHECK_FALSE( static_cast<bool>( u.activity ) );
    CHECK( maul.ammo_remaining() == 7 );
    // NPCs value it only as a melee weapon
    CHECK( u.gun_value( maul, 7 ) == 0.0 );
}
