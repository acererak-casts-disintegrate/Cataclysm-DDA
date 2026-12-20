#include <string>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "dialogue.h"
#include "field_type.h"
#include "map.h"
#include "map_helpers.h"
#include "mapdata.h"
#include "monster.h"
#include "npc.h"
#include "player_helpers.h"
#include "point.h"
#include "talker.h"
#include "type_id.h"

static const field_type_str_id field_fd_fire( "fd_fire" );

static const furn_str_id furn_f_counter( "f_counter" );

static const ter_str_id ter_t_wall( "t_wall" );

namespace
{

const char *const map_query_script = R"(
    local function pos_text(p)
        return string.format("%d,%d,%d", p.x, p.y, p.z)
    end

    -- Everything a tactical power would read about the tiles and creatures around `u`.
    local function probe(ctx, a)
        local u = ctx:u()
        local here = u:pos()
        local function at(dx, dy)
            return { x = here.x + dx, y = here.y + dy, z = here.z }
        end
        local out = {}
        out.ter_wall = ctx:ter(at(2, 0))
        out.ter_floor = ctx:ter(at(1, 1))
        out.furn_counter = ctx:furn(at(0, -2)) or "none"
        out.furn_none = ctx:furn(at(1, 1)) or "none"
        local fires = ctx:fields(at(0, 2))
        out.field_count = #fires
        out.field_id = fires[1] and fires[1].id or "none"
        out.field_intensity = fires[1] and fires[1].intensity or 0
        out.field_dangerous = fires[1] and fires[1].dangerous and 1 or 0
        out.no_fields = #ctx:fields(at(1, 1))
        out.wall_flag = ctx:has_flag(at(2, 0), "WALL") and 1 or 0
        out.floor_flag = ctx:has_flag(at(1, 1), "WALL") and 1 or 0
        out.wall_passable = ctx:passable(at(2, 0)) and 1 or 0
        out.floor_passable = ctx:passable(at(1, 1)) and 1 or 0
        out.wall_cost = ctx:move_cost(at(2, 0))
        out.counter_cost = ctx:move_cost(at(0, -2))
        out.sees_open = ctx:sees(here, at(-4, 0)) and 1 or 0
        out.sees_walled = ctx:sees(here, at(4, 0)) and 1 or 0
        out.sees_short = ctx:sees(here, at(-4, 0), 3) and 1 or 0
        out.cover_counter = ctx:cover(at(0, -7), at(0, -1))
        out.cover_open = ctx:cover(at(-6, 0), at(-1, 0))
        out.distance = ctx:distance(here, at(3, -5))
        local far = { x = here.x + 1000, y = here.y, z = here.z }
        out.far_ter = ctx:ter(far) or "none"
        out.far_passable = ctx:passable(far) and 1 or 0
        out.far_sees = ctx:sees(here, far) and 1 or 0
        return out
    end

    cata.register_handler("test.map.probe", function(ctx)
        return probe(ctx)
    end)
    cata.register_query("test.map.probe_in_query", function(ctx)
        local out = probe(ctx)
        return out.ter_wall == "t_wall" and out.floor_passable == 1
    end)

    -- Creatures within `radius`, nearest first, with what a script can ask of each.
    local function list(ctx, radius)
        local u = ctx:u()
        local out = { count = 0, kinds = "", hostile = 0 }
        local kinds = {}
        for i, t in ipairs(ctx:creatures(u:pos(), radius)) do
            out.count = out.count + 1
            kinds[i] = t:kind()
            if t:kind() == "monster" then
                out.monster_type = t:monster_type()
                out.monster_hp = t:hp_fraction()
                out.monster_attitude = t:attitude_to(u)
                out.monster_pos = pos_text(t:pos())
                out.monster_has_no_id = t:id() == nil and 1 or 0
            end
            if t:attitude_to(u) == "hostile" then
                out.hostile = out.hostile + 1
            end
        end
        out.kinds = table.concat(kinds, ",")
        return out
    end

    cata.register_handler("test.map.creatures", function(ctx, args)
        return list(ctx, args.radius)
    end)
    cata.register_handler("test.map.mark_creatures", function(ctx)
        for _, t in ipairs(ctx:creatures(ctx:u():pos(), 10)) do
            t:set_var("lua_marked", 1)
        end
    end)
    cata.register_query("test.map.mark_in_query", function(ctx)
        for _, t in ipairs(ctx:creatures(ctx:u():pos(), 10)) do
            t:set_var("lua_marked", 1)
        end
        return true
    end)
    cata.register_query("test.map.count_in_query", function(ctx)
        return #ctx:creatures(ctx:u():pos(), 10) >= 2
    end)

    local stashed = nil
    cata.register_handler("test.map.stale_after_run_eoc", function(ctx)
        local first = ctx:creatures(ctx:u():pos(), 10)[1]
        ctx:run_eoc("EOC_LUA_TEST_OUT_CTX", { input = 1 })
        local ok, err = pcall(function() return first:pos() end)
        local again = ctx:creatures(ctx:u():pos(), 10)[1]
        return {
            stale_refused = ok and 0 or 1,
            stale_message = tostring(err),
            fresh_works = again:pos().x ~= nil and 1 or 0,
        }
    end)
    cata.register_handler("test.map.stash", function(ctx)
        stashed = ctx:creatures(ctx:u():pos(), 10)[1]
    end)
    cata.register_handler("test.map.use_stash", function(ctx)
        return { x = stashed:pos().x }
    end)

    cata.register_handler("test.map.bad_args", function(ctx)
        local p = ctx:u():pos()
        local function refused(fn)
            local ok, err = pcall(fn)
            return ok and "accepted" or tostring(err)
        end
        return {
            radius_high = refused(function() ctx:creatures(p, 61) end),
            radius_negative = refused(function() ctx:creatures(p, -1) end),
            radius_fraction = refused(function() ctx:creatures(p, 2.5) end),
            range_high = refused(function() ctx:sees(p, p, 61) end),
            not_position = refused(function() ctx:ter({ 1, 2, 3 }) end),
            partial_position = refused(function() ctx:ter({ x = 1, y = 2 }) end),
            no_flag = refused(function() ctx:has_flag(p) end),
        }
    end)

    -- The plan's gate: every query on every tile within 20 of the player, in one call.
    cata.register_query("test.map.scan", function(ctx, radius)
        local u = ctx:u()
        local c = u:pos()
        local open = 0
        for dx = -radius, radius do
            for dy = -radius, radius do
                local p = { x = c.x + dx, y = c.y + dy, z = c.z }
                local ter = ctx:ter(p)
                local furn = ctx:furn(p)
                local fields = ctx:fields(p)
                local hazard = false
                for _, f in ipairs(fields) do
                    hazard = hazard or f.dangerous
                end
                if ter and not furn and not hazard and ctx:passable(p) and ctx:sees(c, p)
                    and ctx:cover(c, p) == 0 and not ctx:has_flag(p, "DEEP_WATER") then
                    open = open + 1
                end
            end
        end
        -- A tactical power would also list the creatures nearby.
        local nearby = ctx:creatures(c, radius)
        return #nearby > 0 and open or -1
    end)
)";

} // namespace

TEST_CASE( "cata_lua_map_queries", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_map_queries", "map_queries.lua",
                                            map_query_script, &err ) );
    INFO( err );

    clear_map();
    clear_avatar();
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_npcs();
        clear_map();
    } );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms u = you.pos_bub();
    here.ter_set( u + tripoint::east * 2, ter_t_wall );
    here.furn_set( u + tripoint::north * 2, furn_f_counter );
    REQUIRE( here.add_field( u + tripoint::south * 2, field_fd_fire, 1 ) );
    here.build_map_cache( u.z() );

    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "terrain, furniture, fields, flags, movement, sight and cover" ) {
        REQUIRE( cata_lua::run_handler( "test.map.probe", d, {}, &err ) );
        CHECK( d.get_value( "ter_wall" ).str() == "t_wall" );
        CHECK( d.get_value( "ter_floor" ).str() == here.ter( u + tripoint::south_east ).id().str() );
        CHECK( d.get_value( "furn_counter" ).str() == "f_counter" );
        CHECK( d.get_value( "furn_none" ).str() == "none" );
        CHECK( d.get_value( "field_count" ) == 1 );
        CHECK( d.get_value( "field_id" ).str() == "fd_fire" );
        CHECK( d.get_value( "field_intensity" ) == 1 );
        CHECK( d.get_value( "field_dangerous" ) == 1 );
        CHECK( d.get_value( "no_fields" ) == 0 );
        CHECK( d.get_value( "wall_flag" ) == 1 );
        CHECK( d.get_value( "floor_flag" ) == 0 );
        CHECK( d.get_value( "wall_passable" ) == 0 );
        CHECK( d.get_value( "floor_passable" ) == 1 );
        CHECK( d.get_value( "wall_cost" ) == 0 );
        CHECK( d.get_value( "counter_cost" ).dbl() == here.move_cost( u + tripoint::north * 2 ) );
        CHECK( d.get_value( "sees_open" ) == 1 );
        CHECK( d.get_value( "sees_walled" ) == 0 );
        CHECK( d.get_value( "sees_short" ) == 0 );
        // Seen from the north, the counter north of the target gives its coverage.
        CHECK( d.get_value( "cover_counter" ) == 60 );
        CHECK( d.get_value( "cover_open" ) == 0 );
        CHECK( d.get_value( "distance" ) == 5 );
        // Outside the loaded map: nothing there, nothing passable, nothing seen.
        CHECK( d.get_value( "far_ter" ).str() == "none" );
        CHECK( d.get_value( "far_passable" ) == 0 );
        CHECK( d.get_value( "far_sees" ) == 0 );
    }

    SECTION( "map queries work in conditions" ) {
        CHECK( cata_lua::eval_condition( "test.map.probe_in_query", d, {}, &err ) );
        CHECK( err.empty() );
    }

    SECTION( "malformed arguments raise errors" ) {
        REQUIRE( cata_lua::run_handler( "test.map.bad_args", d, {}, &err ) );
        CHECK( d.get_value( "radius_high" ).str().find( "radius must be from 0 to 60" ) !=
               std::string::npos );
        CHECK( d.get_value( "radius_negative" ).str().find( "radius must be from 0 to 60" ) !=
               std::string::npos );
        CHECK( d.get_value( "radius_fraction" ).str().find( "expected integer for radius" ) !=
               std::string::npos );
        CHECK( d.get_value( "range_high" ).str().find( "range must be from 0 to 60" ) !=
               std::string::npos );
        CHECK( d.get_value( "not_position" ).str().find( "expected position" ) != std::string::npos );
        CHECK( d.get_value( "partial_position" ).str().find( "expected position" ) !=
               std::string::npos );
        CHECK( d.get_value( "no_flag" ).str().find( "expected string for flag" ) != std::string::npos );
    }
}

TEST_CASE( "cata_lua_creature_queries", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_map_queries", "map_queries.lua",
                                            map_query_script, &err ) );
    INFO( err );

    clear_map();
    clear_avatar();
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_npcs();
        clear_map();
    } );
    avatar &you = get_avatar();
    const tripoint_bub_ms u = you.pos_bub();
    npc &guy = spawn_npc( ( u + tripoint::west * 2 ).xy(), "test_talker" );
    monster &zombie = spawn_test_monster( "mon_zombie", u + tripoint::east * 4 );
    zombie.set_hp( zombie.get_hp_max() / 2 );
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "nearest first, with kind, type, health and attitude" ) {
        REQUIRE( cata_lua::run_handler( "test.map.creatures", d, { { "radius", diag_value( 10 ) } },
                                        &err ) );
        CHECK( d.get_value( "count" ) == 3 );
        CHECK( d.get_value( "kinds" ).str() == "avatar,npc,monster" );
        CHECK( d.get_value( "monster_type" ).str() == "mon_zombie" );
        CHECK( d.get_value( "monster_hp" ).dbl() == Approx( 0.5 ).margin( 0.05 ) );
        CHECK( d.get_value( "monster_attitude" ).str() == "hostile" );
        CHECK( d.get_value( "monster_has_no_id" ) == 1 );
        const tripoint_abs_ms zp = zombie.pos_abs();
        CHECK( d.get_value( "monster_pos" ).str() ==
               std::to_string( zp.x() ) + "," + std::to_string( zp.y() ) + "," + std::to_string( zp.z() ) );
        CHECK( d.get_value( "hostile" ) == 1 );
    }

    SECTION( "the radius limits the list" ) {
        REQUIRE( cata_lua::run_handler( "test.map.creatures", d, { { "radius", diag_value( 3 ) } },
                                        &err ) );
        CHECK( d.get_value( "count" ) == 2 );
        CHECK( d.get_value( "kinds" ).str() == "avatar,npc" );
        REQUIRE( cata_lua::run_handler( "test.map.creatures", d, { { "radius", diag_value( 0 ) } },
                                        &err ) );
        CHECK( d.get_value( "kinds" ).str() == "avatar" );
    }

    SECTION( "handlers may set variables on listed creatures; queries may not" ) {
        REQUIRE( cata_lua::run_handler( "test.map.mark_creatures", d, {}, &err ) );
        CHECK( zombie.get_value( "lua_marked" ) == 1 );
        CHECK( guy.get_value( "lua_marked" ) == 1 );
        zombie.remove_value( "lua_marked" );

        err.clear();
        CHECK_FALSE( cata_lua::eval_condition( "test.map.mark_in_query", d, {}, &err ) );
        CHECK( err.find( "query context" ) != std::string::npos );
        CHECK_FALSE( zombie.maybe_get_value( "lua_marked" ) );

        err.clear();
        CHECK( cata_lua::eval_condition( "test.map.count_in_query", d, {}, &err ) );
    }

    SECTION( "creature handles expire after ctx:run_eoc and after the call" ) {
        REQUIRE( cata_lua::run_handler( "test.map.stale_after_run_eoc", d, {}, &err ) );
        CHECK( d.get_value( "stale_refused" ) == 1 );
        CHECK( d.get_value( "stale_message" ).str().find( "call ctx:creatures() again" ) !=
               std::string::npos );
        CHECK( d.get_value( "fresh_works" ) == 1 );

        REQUIRE( cata_lua::run_handler( "test.map.stash", d, {}, &err ) );
        err.clear();
        CHECK_FALSE( cata_lua::run_handler( "test.map.use_stash", d, {}, &err ) );
        CHECK( err.find( "expired" ) != std::string::npos );
    }
}

TEST_CASE( "cata_lua_map_scan_stays_inside_the_limits", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_map_queries", "map_queries.lua",
                                            map_query_script, &err ) );
    INFO( err );

    clear_map();
    clear_avatar();
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_map();
    } );
    const int old_instructions = cata_lua::instruction_limit();
    const int old_budget = cata_lua::map_query_budget();
    on_out_of_scope restore_limits( [old_instructions, old_budget]() {
        cata_lua::set_instruction_limit( old_instructions );
        cata_lua::set_map_query_budget( old_budget );
    } );
    dialogue d( get_talker_for( get_avatar() ), nullptr );

    SECTION( "a radius-20 scan of every query fits the default limits" ) {
        REQUIRE( cata_lua::instruction_limit() == 500000 );
        REQUIRE( cata_lua::map_query_budget() == 100000 );
        // An empty test map: every tile within 20 is open floor in sight.
        CHECK( cata_lua::eval_math( "test.map.scan", d, { diag_value( 20 ) }, &err ) ==
               Approx( 41.0 * 41.0 ) );
        CHECK( err.empty() );
        // It also fits in a fifth of the instruction limit, so a real power has room left.
        cata_lua::set_instruction_limit( 100000 );
        err.clear();
        CHECK( cata_lua::eval_math( "test.map.scan", d, { diag_value( 20 ) }, &err ) ==
               Approx( 41.0 * 41.0 ) );
        CHECK( err.empty() );
    }

    SECTION( "the tile budget stops a scan that is too large" ) {
        cata_lua::set_map_query_budget( 1000 );
        CHECK( cata_lua::eval_math( "test.map.scan", d, { diag_value( 20 ) }, &err ) == 0.0 );
        CHECK( err.find( "map query budget (1000 tiles per call) exceeded" ) != std::string::npos );
        // The budget renews with each call into Lua.
        err.clear();
        CHECK( cata_lua::eval_math( "test.map.scan", d, { diag_value( 2 ) }, &err ) ==
               Approx( 25.0 ) );
        CHECK( err.empty() );
    }
}
