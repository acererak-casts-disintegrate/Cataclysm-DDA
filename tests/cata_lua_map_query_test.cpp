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
#include "item.h"
#include "item_location.h"
#include "line.h"
#include "field_type.h"
#include "map.h"
#include "map_helpers.h"
#include "mapdata.h"
#include "monster.h"
#include "npc.h"
#include "player_helpers.h"
#include "point.h"
#include "talker.h"
#include "trap.h"
#include "type_id.h"

static const efftype_id effect_invisibility( "invisibility" );

static const field_type_str_id field_fd_fire( "fd_fire" );

static const itype_id itype_rock( "rock" );

static const furn_str_id furn_f_counter( "f_counter" );

static const mtype_id mon_zombie( "mon_zombie" );

static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_lava( "t_lava" );
static const ter_str_id ter_t_wall( "t_wall" );

static const trap_str_id tr_beartrap_buried( "tr_beartrap_buried" );

namespace
{

const char *const map_query_script = R"(
    local function pos_text(p)
        return string.format("%d,%d,%d", p.x, p.y, p.z)
    end

    -- Everything a tactical power would read about the tiles and creatures around `u`.
    local function probe(ctx)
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
        out.cover_self = ctx:cover(here, here)
        out.sees_self = ctx:sees(here, here, 0) and 1 or 0
        out.distance = ctx:distance(here, at(3, -5))
        out.distance_diagonal = ctx:distance(here, at(4, -5))
        out.ground_floor = ctx:has_floor(here) and 1 or 0
        local air = { x = here.x, y = here.y, z = here.z + 1 }
        out.air_passable = ctx:passable(air) and 1 or 0
        out.air_floor = ctx:has_floor(air) and 1 or 0
        local far = { x = here.x + 1000, y = here.y, z = here.z }
        out.far_ter = ctx:ter(far) or "none"
        out.far_furn = ctx:furn(far) or "none"
        out.far_fields = #ctx:fields(far)
        out.far_flag = ctx:has_flag(far, "WALL") and 1 or 0
        out.far_passable = ctx:passable(far) and 1 or 0
        out.far_floor = ctx:has_floor(far) and 1 or 0
        out.far_cost = ctx:move_cost(far)
        out.far_cover = ctx:cover(here, far)
        out.far_sees = ctx:sees(here, far) and 1 or 0
        return out
    end

    -- Positions far enough apart to overflow 32-bit distance arithmetic.
    cata.register_handler("test.map.far", function(ctx)
        local here = ctx:u():pos()
        local function east(dx)
            return { x = here.x + dx, y = here.y, z = here.z }
        end
        local extreme = { x = -2147483648, y = here.y, z = here.z }
        return {
            d50000 = ctx:distance(here, east(50000)),
            d65536 = ctx:distance(here, east(65536)),
            d_extreme = ctx:distance(here, extreme),
            near_50000 = #ctx:creatures(east(50000), 0),
            near_65536 = #ctx:creatures(east(65536), 0),
            near_extreme = #ctx:creatures(extreme, 60),
            extreme_ter = ctx:ter(extreme) or "none",
            extreme_sees = ctx:sees(here, extreme) and 1 or 0,
            extreme_cover = ctx:cover(extreme, here),
        }
    end)
    cata.register_query("test.map.far_sees_loop", function(ctx)
        local here = ctx:u():pos()
        local far = { x = here.x + 50000, y = here.y, z = here.z }
        for _ = 1, 100 do
            ctx:sees(here, far)
        end
        return true
    end)

    -- A talker that is not a creature, and the player's own health.
    cata.register_handler("test.map.talker_sees", function(ctx, args)
        local u = ctx:u()
        local p = u:pos()
        local far = { x = p.x + 100000, y = p.y, z = p.z }
        local tile = { x = p.x + args.dx, y = p.y, z = p.z }
        ctx:set_context("u_sees", u:sees(tile) and 1 or 0)
        ctx:set_context("u_sees_far", u:sees(far) and 1 or 0)
        for _, t in ipairs(ctx:creatures(p, 10)) do
            if t:kind() == "monster" then
                ctx:set_context("monster_sees", t:sees(tile) and 1 or 0)
            ctx:set_context("u_sees_monster", u:sees(t) and 1 or 0)
            ctx:set_context("u_sees_monster_tile", u:sees(t:pos()) and 1 or 0)
            end
        end
        local n = ctx:npc()
        if n then
            local ok, message = pcall(function() return n:sees(p) end)
            ctx:set_context("sees_error", ok and "none" or tostring(message))
        end
    end)
    cata.register_handler("test.map.off_map_viewer", function(ctx)
        local n = ctx:npc()
        return {
            sees_tile = n:sees(ctx:u():pos()) and 1 or 0,
            sees_u = n:sees(ctx:u()) and 1 or 0,
            seen = ctx:u():sees(n) and 1 or 0,
        }
    end)
    cata.register_handler("test.map.endangered", function(ctx, args)
        local p = ctx:u():pos()
        return { endangered = ctx:u():endangered_at({ x = p.x + args.dx, y = p.y, z = p.z }) and 1 or 0 }
    end)
    cata.register_handler("test.map.other_talker", function(ctx)
        local t = ctx:npc()
        local hp_ok, hp_err = pcall(function() return t:hp_fraction() end)
        local att_ok, att_err = pcall(function() return t:attitude_to(ctx:u()) end)
        return {
            kind = t:kind(),
            monster_type = t:monster_type() or "none",
            hallucination = t:is_hallucination() and 1 or 0,
            hp_error = hp_ok and "accepted" or tostring(hp_err),
            attitude_error = att_ok and "accepted" or tostring(att_err),
            u_hp = ctx:u():hp_fraction(),
        }
    end)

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
        local out = { count = 0, kinds = "", hostile = 0, hallucinations = 0 }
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
            if t:is_hallucination() then
                out.hallucinations = out.hallucinations + 1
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

    cata.register_handler("test.map.pain", function(ctx)
        local u, other = ctx:u():pain(), ctx:npc():pain()
        return {
            u_pain = u,
            npc_pain = other,
            integers = math.type(u) == "integer" and math.type(other) == "integer",
        }
    end)
)";

} // namespace

TEST_CASE( "cata_lua_map_queries", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    const bool loaded = cata_lua::load_chunk_for_test( "test_lua_map_queries", "map_queries.lua",
                        map_query_script, &err );
    INFO( err );
    REQUIRE( loaded );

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
        CHECK( d.get_value( "cover_counter" ).dbl() == furn_f_counter->coverage );
        CHECK( d.get_value( "cover_open" ) == 0 );
        CHECK( d.get_value( "cover_self" ) == 0 );
        CHECK( d.get_value( "sees_self" ) == 1 );
        CHECK( d.get_value( "distance" ) == 5 );
        CHECK( d.get_value( "ground_floor" ) == 1 );
        // Open air moves like floor, but has nothing to stand on.
        CHECK( d.get_value( "air_passable" ) == 1 );
        CHECK( d.get_value( "air_floor" ) == 0 );
        // Outside the loaded map: nothing there, nothing passable, nothing seen.
        CHECK( d.get_value( "far_ter" ).str() == "none" );
        CHECK( d.get_value( "far_furn" ).str() == "none" );
        CHECK( d.get_value( "far_fields" ) == 0 );
        CHECK( d.get_value( "far_flag" ) == 0 );
        CHECK( d.get_value( "far_passable" ) == 0 );
        CHECK( d.get_value( "far_floor" ) == 0 );
        CHECK( d.get_value( "far_cost" ) == 0 );
        CHECK( d.get_value( "far_cover" ) == 0 );
        CHECK( d.get_value( "far_sees" ) == 0 );
    }

    SECTION( "distance follows the circular-distance option" ) {
        restore_on_out_of_scope restore_trigdist( trigdist );
        trigdist = true;
        REQUIRE( cata_lua::run_handler( "test.map.probe", d, {}, &err ) );
        CHECK( d.get_value( "distance_diagonal" ) == 6 );
        trigdist = false;
        REQUIRE( cata_lua::run_handler( "test.map.probe", d, {}, &err ) );
        CHECK( d.get_value( "distance_diagonal" ) == 5 );
    }

    SECTION( "positions far apart do not overflow" ) {
        restore_on_out_of_scope restore_trigdist( trigdist );
        for( const bool circular : {
                 true, false
             } ) {
            CAPTURE( circular );
            trigdist = circular;
            REQUIRE( cata_lua::run_handler( "test.map.far", d, {}, &err ) );
            CHECK( d.get_value( "d50000" ) == 50000 );
            CHECK( d.get_value( "d65536" ) == 65536 );
            CHECK( d.get_value( "d_extreme" ).dbl() ==
                   Approx( static_cast<double>( you.pos_abs().x() ) + 2147483648.0 ) );
            CHECK( d.get_value( "near_50000" ) == 0 );
            CHECK( d.get_value( "near_65536" ) == 0 );
            CHECK( d.get_value( "near_extreme" ) == 0 );
            CHECK( d.get_value( "extreme_ter" ).str() == "none" );
            CHECK( d.get_value( "extreme_sees" ) == 0 );
            CHECK( d.get_value( "extreme_cover" ) == 0 );
        }
        // Each far look still costs its range, so a loop of them runs out of budget.
        const int old_budget = cata_lua::map_query_budget();
        on_out_of_scope restore_budget( [old_budget]() {
            cata_lua::set_map_query_budget( old_budget );
        } );
        cata_lua::set_map_query_budget( 1000 );
        err.clear();
        CHECK_FALSE( cata_lua::eval_condition( "test.map.far_sees_loop", d, {}, &err ) );
        CHECK( err.find( "map query budget" ) != std::string::npos );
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
    const bool loaded = cata_lua::load_chunk_for_test( "test_lua_map_queries", "map_queries.lua",
                        map_query_script, &err );
    INFO( err );
    REQUIRE( loaded );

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
        CHECK( d.get_value( "hallucinations" ) == 0 );
    }

    SECTION( "equal distances come in position order, and hallucinations are marked" ) {
        monster &phantom = spawn_test_monster( "mon_zombie", u + tripoint::north * 2 );
        phantom.hallucination = true;
        REQUIRE( cata_lua::run_handler( "test.map.creatures", d, { { "radius", diag_value( 3 ) } },
                                        &err ) );
        // The NPC and the hallucination are both 2 away; the one further north comes first.
        CHECK( d.get_value( "kinds" ).str() == "avatar,monster,npc" );
        CHECK( d.get_value( "hallucinations" ) == 1 );
    }

    SECTION( "a talker that is not a creature" ) {
        item rock( itype_rock );
        you.wield( rock );
        item_location wielded = you.get_wielded_item();
        REQUIRE( wielded );
        dialogue with_item( get_talker_for( you ), get_talker_for( wielded ) );
        REQUIRE( cata_lua::run_handler( "test.map.other_talker", with_item, {}, &err ) );
        CHECK( with_item.get_value( "kind" ).str() == "other" );
        CHECK( with_item.get_value( "monster_type" ).str() == "none" );
        CHECK( with_item.get_value( "hallucination" ) == 0 );
        CHECK( with_item.get_value( "hp_error" ).str().find( "needs a creature talker" ) !=
               std::string::npos );
        CHECK( with_item.get_value( "attitude_error" ).str().find( "needs a creature talker" ) !=
               std::string::npos );
        CHECK( with_item.get_value( "u_hp" ).dbl() == Approx( 1.0 ) );
    }

    SECTION( "t:pain() is raw pain, and 0 for a talker that is not a creature" ) {
        you.set_pain( 20 );
        you.set_painkiller( 50 );
        REQUIRE( you.get_perceived_pain() < 20 );
        zombie.set_pain( 7 );
        dialogue with_monster( get_talker_for( you ), get_talker_for( zombie ) );
        REQUIRE( cata_lua::run_handler( "test.map.pain", with_monster, {}, &err ) );
        CHECK( with_monster.get_value( "u_pain" ) == 20 );
        CHECK( with_monster.get_value( "npc_pain" ) == 7 );
        CHECK( with_monster.get_value( "integers" ) == 1 );

        item rock( itype_rock );
        you.wield( rock );
        item_location wielded = you.get_wielded_item();
        REQUIRE( wielded );
        dialogue with_item( get_talker_for( you ), get_talker_for( wielded ) );
        REQUIRE( cata_lua::run_handler( "test.map.pain", with_item, {}, &err ) );
        CHECK( with_item.get_value( "npc_pain" ) == 0 );
        CHECK( with_item.get_value( "integers" ) == 1 );
    }

    SECTION( "t:sees() follows the game's own sight" ) {
        set_time_to_day();
        map &here = get_map();
        const auto look = [&]() {
            here.invalidate_map_cache( u.z() );
            here.build_map_cache( u.z(), true );
            here.update_visibility_cache( u.z() );
            REQUIRE( cata_lua::run_handler( "test.map.talker_sees", d, { { "dx", diag_value( 6 ) } },
                                            &err ) );
        };
        look();
        CHECK( d.get_value( "u_sees" ) == 1 );
        CHECK( d.get_value( "u_sees_far" ) == 0 );
        CHECK( d.get_value( "monster_sees" ) == 1 );
        // A wall between the zombie, 4 east, and the tile 6 east, blocks both.
        for( int y = -10; y <= 10; ++y ) {
            here.ter_set( u + tripoint( 5, y, 0 ), ter_t_wall );
        }
        look();
        CHECK( d.get_value( "u_sees" ) == 0 );
        CHECK( d.get_value( "monster_sees" ) == 0 );

        item rock( itype_rock );
        you.wield( rock );
        item_location wielded = you.get_wielded_item();
        REQUIRE( wielded );
        dialogue with_item( get_talker_for( you ), get_talker_for( wielded ) );
        REQUIRE( cata_lua::run_handler( "test.map.talker_sees", with_item,
        { { "dx", diag_value( 6 ) } }, &err ) );
        CHECK( with_item.get_value( "sees_error" ).str().find( "needs a creature talker" ) !=
               std::string::npos );
    }

    SECTION( "t:sees() of a creature is not t:sees() of its tile" ) {
        set_time_to_day();
        zombie.add_effect( effect_invisibility, 1_hours );
        REQUIRE( cata_lua::run_handler( "test.map.talker_sees", d, { { "dx", diag_value( 6 ) } },
                                        &err ) );
        CHECK( d.get_value( "u_sees_monster_tile" ) == 1 );
        CHECK( d.get_value( "u_sees_monster" ) == 0 );
        zombie.remove_effect( effect_invisibility );
        REQUIRE( cata_lua::run_handler( "test.map.talker_sees", d, { { "dx", diag_value( 6 ) } },
                                        &err ) );
        CHECK( d.get_value( "u_sees_monster" ) == 1 );
    }

    SECTION( "a viewer outside the loaded map sees nothing" ) {
        monster distant( mon_zombie );
        distant.spawn( you.pos_abs() + tripoint::west * 1000 );
        dialogue with_distant( get_talker_for( you ), get_talker_for( distant ) );
        REQUIRE( cata_lua::run_handler( "test.map.off_map_viewer", with_distant, {}, &err ) );
        CHECK( with_distant.get_value( "sees_tile" ) == 0 );
        CHECK( with_distant.get_value( "sees_u" ) == 0 );
        CHECK( with_distant.get_value( "seen" ) == 0 );
    }

    SECTION( "t:endangered_at() knows fields, lava and known traps, but not hidden traps" ) {
        map &here = get_map();
        const tripoint_bub_ms tile = u + tripoint::east;
        const auto endangered = [&]() {
            REQUIRE( cata_lua::run_handler( "test.map.endangered", d, { { "dx", diag_value( 1 ) } },
                                            &err ) );
            return d.get_value( "endangered" ) == 1;
        };
        CHECK_FALSE( endangered() );
        here.add_field( tile, field_fd_fire, 1 );
        CHECK( endangered() );
        here.remove_field( tile, field_fd_fire );
        CHECK_FALSE( endangered() );
        here.ter_set( tile, ter_t_lava );
        CHECK( endangered() );
        here.ter_set( tile, ter_t_floor );
        here.trap_set( tile, tr_beartrap_buried );
        CHECK_FALSE( endangered() );
        you.add_known_trap( tile, here.tr_at( tile ) );
        CHECK( endangered() );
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
    const bool loaded = cata_lua::load_chunk_for_test( "test_lua_map_queries", "map_queries.lua",
                        map_query_script, &err );
    INFO( err );
    REQUIRE( loaded );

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
        REQUIRE( cata_lua::map_query_budget() == 250000 );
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
