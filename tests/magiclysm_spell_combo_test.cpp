#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "creature_tracker.h"
#include "event.h"
#include "event_bus.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "global_vars.h"
#include "json.h"
#include "json_loader.h"
#include "magic.h"
#include "map.h"
#include "map_helpers.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "player_helpers.h"
#include "point.h"
#include "string_formatter.h"
#include "type_id.h"

// Magiclysm spell combinations (data/mods/Magiclysm/lua/spell_combos.lua).  These tests run
// when Magiclysm is loaded (--mods=magiclysm) and return early otherwise.

static const efftype_id effect_bio_acidburn( "bio_acidburn" );
static const efftype_id effect_bio_weave( "bio_weave" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_synaptic_stim( "synaptic_stim" );

static const mtype_id mon_tanglevine( "mon_tanglevine" );

static const spell_id spell_bio_acidicspray( "bio_acidicspray" );
static const spell_id spell_biomancer_paralytic_dart( "biomancer_paralytic_dart" );
static const spell_id spell_bleed( "bleed" );
static const spell_id spell_chilling_touch( "chilling_touch" );
static const spell_id spell_druid_rootstrike( "druid_rootstrike" );
static const spell_id spell_druid_veggrasp( "druid_veggrasp" );
static const spell_id spell_druid_woodshaft( "druid_woodshaft" );
static const spell_id spell_eshaper_piercing_bolt( "eshaper_piercing_bolt" );
static const spell_id spell_eshaper_rockbolt( "eshaper_rockbolt" );
static const spell_id spell_fireball( "fireball" );
static const spell_id spell_ice_spike( "ice_spike" );
static const spell_id spell_jolt( "jolt" );
static const spell_id spell_laze( "laze" );
static const spell_id spell_light_healing( "light_healing" );
static const spell_id spell_magic_missile( "magic_missile" );
static const spell_id spell_magiclysm_combo_thermal_fracture( "magiclysm_combo_thermal_fracture" );
static const spell_id spell_magus_light_target( "magus_light_target" );
static const spell_id spell_rupture( "rupture" );
static const spell_id spell_seismic_stomp( "seismic_stomp" );
static const spell_id spell_stormshaper_wall_of_fog( "stormshaper_wall_of_fog" );
static const spell_id spell_taze( "taze" );

namespace
{

bool magiclysm_loaded()
{
    return spell_magiclysm_combo_thermal_fracture.is_valid();
}

bool combos_active()
{
    return magiclysm_loaded() && cata_lua::is_enabled() &&
           cata_lua::has_event_handler( event_type::character_casts_spell );
}

// Reports a completed cast the way spell::cast_spell_effect does, without the spell's own
// effect, so only the combination acts on the target.
void report_cast( Character &caster, const spell_id &sp, const tripoint_bub_ms &target,
                  int difficulty = -1 )
{
    const spell cast( sp );
    get_event_bus().send<event_type::character_casts_spell>( caster.getID(), sp,
            cast.spell_class(), difficulty < 0 ? cast.get_difficulty( caster ) : difficulty, 0, 0, 0,
            get_map().get_abs( target ).raw() );
}

std::string saved_state_json()
{
    std::ostringstream os;
    JsonOut jo( os );
    jo.start_object();
    cata_lua::serialize_state( jo );
    jo.end_object();
    return os.str();
}

void load_saved_state_json( const std::string &json )
{
    JsonValue jv = json_loader::from_string( json );
    JsonObject jo = jv.get_object();
    jo.allow_omitted_members();
    cata_lua::unserialize_state( jo );
}

// Whether the save records that `who` has discovered `combo`.
bool discovered( const Character &who, const std::string &combo )
{
    JsonValue jv = json_loader::from_string( saved_state_json() );
    JsonObject root = jv.get_object();
    root.allow_omitted_members();
    if( !root.has_object( "lua_state" ) ) {
        return false;
    }
    JsonObject state = root.get_object( "lua_state" );
    state.allow_omitted_members();
    if( !state.has_object( "magiclysm" ) ) {
        return false;
    }
    JsonObject store = state.get_object( "magiclysm" );
    store.allow_omitted_members();
    if( !store.has_object( "discovered" ) ) {
        return false;
    }
    JsonObject all = store.get_object( "discovered" );
    all.allow_omitted_members();
    const std::string key = std::to_string( who.getID().get_value() );
    if( !all.has_object( key ) ) {
        return false;
    }
    JsonObject mine = all.get_object( key );
    mine.allow_omitted_members();
    return mine.has_bool( combo ) && mine.get_bool( combo );
}

// A fresh map, no combination state, and a clock far from any remembered cast.  The clock
// only moves forward in these tests: the script keeps recent casts by turn, so winding it back
// could put old casts inside a new window.
void reset_combos()
{
    clear_map();
    clear_avatar();
    load_saved_state_json( "{}" );
    calendar::turn += 1_hours;
}

double var_of( const Character &who, const std::string &name )
{
    const diag_value *val = who.maybe_get_value( name );
    return val == nullptr ? 0.0 : val->dbl();
}

int count_messages( const std::string &text )
{
    int found = 0;
    for( const std::pair<std::string, std::string> &msg : Messages::recent_messages( 50 ) ) {
        if( msg.second == text ) {
            ++found;
        }
    }
    return found;
}

int count_tanglevines_near( const tripoint_bub_ms &pos )
{
    int found = 0;
    for( monster &critter : g->all_monsters() ) {
        if( critter.type->id == mon_tanglevine && critter.friendly != 0 &&
            square_dist( critter.pos_bub(), pos ) <= 1 ) {
            ++found;
        }
    }
    return found;
}

enum class outcome {
    damages_target,
    stuns_target,
    burns_target,
    exsanguinates,
    stimulates_caster,
    weaves_caster,
    grows_tanglevine,
};

struct combo_case {
    std::string id;
    spell_id first;
    spell_id second;
    outcome result;
};

const std::vector<combo_case> &all_combos()
{
    static const std::vector<combo_case> cases = {
        { "thermal_fracture", spell_chilling_touch, spell_eshaper_rockbolt, outcome::damages_target },
        { "overclock", spell_jolt, spell_taze, outcome::stimulates_caster },
        { "grave_bloom", spell_bleed, spell_druid_woodshaft, outcome::grows_tanglevine },
        { "quickened_flesh", spell_magic_missile, spell_light_healing, outcome::weaves_caster },
        { "thermal_shock", spell_ice_spike, spell_fireball, outcome::damages_target },
        { "charged_mist", spell_stormshaper_wall_of_fog, spell_jolt, outcome::damages_target },
        { "crushing_blow", spell_seismic_stomp, spell_eshaper_rockbolt, outcome::stuns_target },
        { "impaling_thicket", spell_druid_veggrasp, spell_druid_rootstrike, outcome::damages_target },
        { "marked_strike", spell_magus_light_target, spell_magic_missile, outcome::damages_target },
        { "exsanguinate", spell_bleed, spell_rupture, outcome::exsanguinates },
        { "ionised_beam", spell_taze, spell_laze, outcome::damages_target },
        { "dissolve", spell_biomancer_paralytic_dart, spell_bio_acidicspray, outcome::burns_target },
    };
    return cases;
}

// Casts the combination's two spells at a hostile two tiles east of the caster, two turns
// apart, and checks that the combination fired and did what it should.
void check_combo_fires( Character &caster, const combo_case &combo )
{
    CAPTURE( combo.id );
    const tripoint_bub_ms target = caster.pos_bub() + tripoint::east * 2;
    monster &zombie = spawn_test_monster( "mon_test_zombie", target );
    const bodypart_id torso( "torso" );
    caster.set_part_hp_cur( torso, caster.get_part_hp_max( torso ) - 10 );
    const int torso_before = caster.get_part_hp_cur( torso );

    // Seismic Stomp is centred on the caster, so the event names the caster's tile.
    report_cast( caster, combo.first,
                 combo.first == spell_seismic_stomp ? caster.pos_bub() : target );
    calendar::turn += 2_turns;
    CHECK_FALSE( discovered( caster, combo.id ) );
    report_cast( caster, combo.second, target );

    CHECK( discovered( caster, combo.id ) );
    switch( combo.result ) {
        case outcome::damages_target:
            CHECK( zombie.get_hp() < zombie.get_hp_max() );
            break;
        case outcome::stuns_target:
            CHECK( zombie.has_effect( effect_stunned ) );
            break;
        case outcome::burns_target:
            CHECK( zombie.has_effect( effect_bio_acidburn ) );
            break;
        case outcome::exsanguinates:
            CHECK( zombie.get_hp() < zombie.get_hp_max() );
            // A quarter of 10 damage at level 0, rounded down.
            CHECK( caster.get_part_hp_cur( torso ) == torso_before + 2 );
            break;
        case outcome::stimulates_caster:
            CHECK( caster.has_effect( effect_synaptic_stim ) );
            CHECK( caster.get_effect_dur( effect_synaptic_stim ) == 10_turns );
            break;
        case outcome::weaves_caster:
            CHECK( caster.has_effect( effect_bio_weave ) );
            CHECK( caster.get_effect_dur( effect_bio_weave ) == 1_minutes );
            break;
        case outcome::grows_tanglevine:
            CHECK( count_tanglevines_near( caster.pos_bub() ) == 1 );
            break;
    }
}

} // namespace

TEST_CASE( "magiclysm_spell_combos_fire_for_the_avatar_and_npcs", "[lua][magiclysm]" )
{
    if( !combos_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        load_saved_state_json( "{}" );
        clear_npcs();
        clear_map();
        clear_avatar();
    } );

    for( const combo_case &combo : all_combos() ) {
        SECTION( combo.id + " for the avatar" ) {
            reset_combos();
            check_combo_fires( get_avatar(), combo );
        }
        SECTION( combo.id + " for an NPC" ) {
            reset_combos();
            npc &caster = spawn_npc( get_avatar().pos_bub().xy() + point::south * 6, "test_talker" );
            check_combo_fires( caster, combo );
            CHECK_FALSE( discovered( get_avatar(), combo.id ) );
        }
    }
}

TEST_CASE( "magiclysm_spell_combos_need_order_window_and_target", "[lua][magiclysm]" )
{
    if( !combos_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        load_saved_state_json( "{}" );
        clear_npcs();
        clear_map();
        clear_avatar();
    } );
    reset_combos();
    avatar &you = get_avatar();
    const tripoint_bub_ms target = you.pos_bub() + tripoint::east * 2;

    SECTION( "one cast alone does nothing" ) {
        report_cast( you, spell_jolt, target );
        calendar::turn += 2_turns;
        CHECK_FALSE( discovered( you, "overclock" ) );
        CHECK_FALSE( you.has_effect( effect_synaptic_stim ) );
    }

    SECTION( "the wrong order does nothing" ) {
        report_cast( you, spell_taze, target );
        calendar::turn += 2_turns;
        report_cast( you, spell_jolt, target );
        CHECK_FALSE( discovered( you, "overclock" ) );
        CHECK_FALSE( you.has_effect( effect_synaptic_stim ) );
    }

    SECTION( "the window is 10 turns" ) {
        report_cast( you, spell_jolt, target );
        calendar::turn += 11_turns;
        report_cast( you, spell_taze, target );
        CHECK_FALSE( discovered( you, "overclock" ) );

        // The taze above was remembered, but it is not the first half of anything.
        calendar::turn += 1_hours;
        report_cast( you, spell_jolt, target );
        calendar::turn += 10_turns;
        report_cast( you, spell_taze, target );
        CHECK( discovered( you, "overclock" ) );
    }

    SECTION( "difficulty 0 casts do not count" ) {
        report_cast( you, spell_jolt, target, 0 );
        calendar::turn += 2_turns;
        report_cast( you, spell_taze, target );
        CHECK_FALSE( discovered( you, "overclock" ) );
    }

    SECTION( "same-school casts must land within 1 tile of each other" ) {
        spawn_test_monster( "mon_test_zombie", target );
        report_cast( you, spell_taze, target + tripoint::north * 2 );
        calendar::turn += 2_turns;
        report_cast( you, spell_laze, target );
        CHECK_FALSE( discovered( you, "ionised_beam" ) );

        report_cast( you, spell_taze, target + tripoint::north );
        calendar::turn += 2_turns;
        report_cast( you, spell_laze, target );
        CHECK( discovered( you, "ionised_beam" ) );
    }

    SECTION( "crushing blow reaches anything inside the stomp's blast" ) {
        // Level 0: radius 3.
        report_cast( you, spell_seismic_stomp, you.pos_bub() );
        calendar::turn += 1_turns;
        report_cast( you, spell_eshaper_rockbolt, you.pos_bub() + tripoint::east * 4 );
        CHECK_FALSE( discovered( you, "crushing_blow" ) );
        report_cast( you, spell_seismic_stomp, you.pos_bub() );
        calendar::turn += 1_turns;
        report_cast( you, spell_eshaper_rockbolt, you.pos_bub() + tripoint::east * 3 );
        CHECK( discovered( you, "crushing_blow" ) );

        // Level 5: radius 8.  The discovery is already made, so the stun shows it fired.
        you.magic->learn_spell( spell_seismic_stomp, you, true );
        you.magic->get_spell( spell_seismic_stomp ).set_level( you, 5 );
        const tripoint_bub_ms far_target = you.pos_bub() + tripoint::east * 8;
        monster &zombie = spawn_test_monster( "mon_test_zombie", far_target );
        calendar::turn += 1_hours;
        report_cast( you, spell_seismic_stomp, you.pos_bub() );
        calendar::turn += 1_turns;
        report_cast( you, spell_eshaper_rockbolt, far_target );
        CHECK( zombie.has_effect( effect_stunned ) );
    }

    SECTION( "a cast that completes a combination cannot start another" ) {
        // Ice Spike then Fireball fires Thermal Shock.  The Earthshaper cast that follows must
        // not pair with the spent Ice Spike to fire Thermal Fracture.
        report_cast( you, spell_ice_spike, target );
        calendar::turn += 1_turns;
        report_cast( you, spell_fireball, target );
        CHECK( discovered( you, "thermal_shock" ) );
        calendar::turn += 1_turns;
        report_cast( you, spell_eshaper_piercing_bolt, target );
        CHECK_FALSE( discovered( you, "thermal_fracture" ) );
    }

    SECTION( "each combination has its own 10 minute cooldown" ) {
        Messages::clear_messages();
        report_cast( you, spell_jolt, target );
        calendar::turn += 1_turns;
        report_cast( you, spell_taze, target );
        REQUIRE( you.has_effect( effect_synaptic_stim ) );
        CHECK( count_messages( "You discover a spell combination: Overclock!" ) == 1 );

        // A different combination fires straight away: there is no shared lockout.
        calendar::turn += 1_turns;
        report_cast( you, spell_magic_missile, target );
        calendar::turn += 1_turns;
        report_cast( you, spell_light_healing, target );
        CHECK( you.has_effect( effect_bio_weave ) );

        // Overclock itself waits out its cooldown.
        you.remove_effect( effect_synaptic_stim );
        calendar::turn += 1_turns;
        report_cast( you, spell_jolt, target );
        calendar::turn += 1_turns;
        report_cast( you, spell_taze, target );
        CHECK_FALSE( you.has_effect( effect_synaptic_stim ) );

        calendar::turn += 10_minutes;
        report_cast( you, spell_jolt, target );
        calendar::turn += 1_turns;
        report_cast( you, spell_taze, target );
        CHECK( you.has_effect( effect_synaptic_stim ) );
        // The discovery line shows only the first time.
        CHECK( count_messages( "You discover a spell combination: Overclock!" ) == 1 );
    }

    SECTION( "the effect scales with the level of the second spell" ) {
        you.magic->learn_spell( spell_rupture, you, true );
        const bodypart_id torso( "torso" );
        // Level 10: 10 + 8 damage heals 4.  Level 15: 22 heals 5.  Level 30: 34 is capped at 5.
        const std::vector<std::pair<int, int>> heal_at_level = { { 10, 4 }, { 15, 5 }, { 30, 5 } };
        for( const auto &[level, heal] : heal_at_level ) {
            CAPTURE( level );
            you.magic->get_spell( spell_rupture ).set_level( you, level );
            calendar::turn += 1_hours;
            spawn_test_monster( "mon_test_zombie", target );
            you.set_part_hp_cur( torso, you.get_part_hp_max( torso ) - 10 );
            report_cast( you, spell_bleed, target );
            calendar::turn += 1_turns;
            report_cast( you, spell_rupture, target );
            CHECK( you.get_part_hp_cur( torso ) == you.get_part_hp_max( torso ) - 10 +
                   heal );
            clear_creatures();
        }
    }
}

TEST_CASE( "magiclysm_spell_combo_discovery_and_cooldown_survive_a_save", "[lua][magiclysm]" )
{
    if( !combos_active() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        load_saved_state_json( "{}" );
        clear_npcs();
        clear_map();
        clear_avatar();
    } );
    reset_combos();
    avatar &you = get_avatar();
    const tripoint_bub_ms target = you.pos_bub() + tripoint::east * 2;

    report_cast( you, spell_jolt, target );
    calendar::turn += 1_turns;
    report_cast( you, spell_taze, target );
    REQUIRE( discovered( you, "overclock" ) );
    const std::string saved = saved_state_json();

    load_saved_state_json( "{}" );
    CHECK_FALSE( discovered( you, "overclock" ) );

    load_saved_state_json( saved );
    CHECK( discovered( you, "overclock" ) );
    CHECK( saved_state_json() == saved );

    // The cooldown came back with the save.
    you.remove_effect( effect_synaptic_stim );
    calendar::turn += 1_turns;
    report_cast( you, spell_jolt, target );
    calendar::turn += 1_turns;
    report_cast( you, spell_taze, target );
    CHECK_FALSE( you.has_effect( effect_synaptic_stim ) );

    // So did the discovery: the combination fires again without the discovery line.
    Messages::clear_messages();
    calendar::turn += 10_minutes;
    report_cast( you, spell_jolt, target );
    calendar::turn += 1_turns;
    report_cast( you, spell_taze, target );
    CHECK( you.has_effect( effect_synaptic_stim ) );
    CHECK( count_messages( "You discover a spell combination: Overclock!" ) == 0 );
}

// The JSON-only Thermal Fracture in spell_combos_json_comparison.json, written for comparison
// with the Lua version.  It works in builds with or without Lua.
TEST_CASE( "magiclysm_json_only_thermal_fracture_matches_the_lua_combo", "[lua][magiclysm]" )
{
    if( !magiclysm_loaded() ) {
        return;
    }
    global_variables &globals = get_globals();
    on_out_of_scope cleanup( [&globals]() {
        globals.remove_global_value( "magiclysm_combo_json_comparison" );
        load_saved_state_json( "{}" );
        clear_map();
        clear_avatar();
    } );
    reset_combos();
    avatar &you = get_avatar();
    const tripoint_bub_ms target = you.pos_bub() + tripoint::east * 2;

    if( combos_active() ) {
        // Put the Lua Thermal Fracture on cooldown, so only the JSON version can fire below.
        report_cast( you, spell_chilling_touch, target );
        calendar::turn += 1_turns;
        report_cast( you, spell_eshaper_rockbolt, target );
        REQUIRE( discovered( you, "thermal_fracture" ) );
    }

    // Off by default.
    calendar::turn += 1_turns;
    monster &zombie = spawn_test_monster( "mon_test_zombie", target );
    report_cast( you, spell_chilling_touch, target );
    calendar::turn += 1_turns;
    report_cast( you, spell_eshaper_rockbolt, target );
    CHECK( zombie.get_hp() == zombie.get_hp_max() );
    CHECK( var_of( you, "magiclysm_combo_json_thermal_fracture_known" ) == 0 );

    globals.set_global_value( "magiclysm_combo_json_comparison", 1 );
    Messages::clear_messages();
    calendar::turn += 1_turns;
    report_cast( you, spell_chilling_touch, target );
    calendar::turn += 11_turns;
    report_cast( you, spell_eshaper_rockbolt, target );
    CHECK( zombie.get_hp() == zombie.get_hp_max() );

    report_cast( you, spell_chilling_touch, target );
    calendar::turn += 10_turns;
    report_cast( you, spell_eshaper_rockbolt, target );
    CHECK( zombie.get_hp() < zombie.get_hp_max() );
    CHECK( var_of( you, "magiclysm_combo_json_thermal_fracture_known" ) == 1 );
    CHECK( count_messages( "You discover a spell combination: Thermal Fracture!" ) == 1 );

    // Its cooldown holds too.
    const int hp_after = zombie.get_hp();
    calendar::turn += 1_turns;
    report_cast( you, spell_chilling_touch, target );
    calendar::turn += 1_turns;
    report_cast( you, spell_eshaper_rockbolt, target );
    CHECK( zombie.get_hp() == hp_after );
}

// A build without Lua still loads Magiclysm, with no combinations.
TEST_CASE( "magiclysm_loads_without_lua", "[lua][magiclysm]" )
{
    if( !magiclysm_loaded() ) {
        return;
    }
    static const mod_id mod_magiclysm( "magiclysm" );
    CHECK( mod_magiclysm->lua_optional );
    if( cata_lua::is_enabled() ) {
        CHECK( cata_lua::has_event_handler( event_type::character_casts_spell ) );
        return;
    }
    CHECK_FALSE( cata_lua::has_event_handler( event_type::character_casts_spell ) );
    reset_combos();
    avatar &you = get_avatar();
    report_cast( you, spell_jolt, you.pos_bub() );
    calendar::turn += 1_turns;
    report_cast( you, spell_taze, you.pos_bub() );
    CHECK_FALSE( you.has_effect( effect_synaptic_stim ) );
}
