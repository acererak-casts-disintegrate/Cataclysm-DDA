#include <cstddef>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "avatar.h"
#include "bionics.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "character_id.h"
#include "condition.h"
#include "coordinates.h"
#include "debug.h"
#include "dialogue.h"
#include "effect_on_condition.h"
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
#include "math_parser.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "monster.h"
#include "mutation.h"
#include "npc.h"
#include "player_helpers.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "skill.h"
#include "string_formatter.h"
#include "talker.h"
#include "type_id.h"
#include "units.h"

static const proficiency_id prof_knapping( "prof_knapping" );

static const recipe_id recipe_cudgel( "cudgel" );

static const skill_id skill_swimming( "swimming" );

static const spell_id spell_test_eoc_spell( "test_eoc_spell" );
static const spell_id spell_test_spell_json( "test_spell_json" );
static const spell_id spell_test_spell_pew( "test_spell_pew" );

static const trait_id trait_SPIRITUAL( "SPIRITUAL" );

namespace
{

double eval_math_u( const std::string &expr, dialogue &d )
{
    math_exp exp;
    REQUIRE( exp.parse( expr ) );
    return exp.eval( d );
}

bool eval_json_cond( const std::string &json_str, const_dialogue const &d )
{
    JsonValue jv = json_loader::from_string( json_str );
    JsonObject jo = jv.get_object();
    conditional_t cond( jo );
    return cond( d );
}

void run_json_effect( const std::string &json_str, dialogue &d )
{
    JsonValue jv = json_loader::from_string( json_str );
    JsonObject jo = jv.get_object();
    talk_effect_t eff;
    eff.load_effect( jo, "effect", "test_data" );
    eff.apply( d );
}

// The object serialize_state() writes its "lua_state" member into.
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

} // namespace

TEST_CASE( "cata_lua_restricted_stdlib_and_mod_isolation", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        CHECK_FALSE( cata_lua::has_handler( "test.stdlib" ) );
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_mod_a", "mod_a.lua", R"(
        secret_mod_a_global = 42
        cata.register_service("test.shared_svc", {
            bonus = function(x) return x + 7 end
        })
        cata.register_query("test.stdlib_safe", function(ctx)
            local blocked = {
                io, os, debug, package, coroutine,
                dofile, loadfile, load, collectgarbage,
                math.random, math.randomseed
            }
            for i = 1, 11 do
                if blocked[i] ~= nil then
                    return false
                end
            end
            local ok = pcall(function() cata.injected = 1 end)
            return (not ok) and (string.len("abc") == 3) and (math.floor(3.9) == 3)
        end)
    )", &err ) );
    INFO( err );

    REQUIRE( cata_lua::load_chunk_for_test( "test_mod_b", "mod_b.lua", R"(
        cata.register_query("test.env_isolated", function(ctx)
            return secret_mod_a_global == nil
        end)
        cata.register_query("test.service_call", function(ctx, x)
            local svc = cata.get_service("test.shared_svc")
            return svc and svc.bonus(x) or -1
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );

    CHECK( eval_json_cond( R"({ "lua": "test.stdlib_safe" })", d ) );
    CHECK( eval_json_cond( R"({ "lua": "test.env_isolated" })", d ) );
    CHECK( eval_math_u( "lua('test.service_call', 5)", d ) == Approx( 12.0 ) );
}

TEST_CASE( "cata_lua_mods_cannot_rewrite_each_others_tables", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    // Mod A registers first, then tries every route it has to shared tables.
    REQUIRE( cata_lua::load_chunk_for_test( "test_iso_a", "iso_a.lua", R"(
        cata.register_query("test.iso_a_view", function(ctx)
            return string == nil and string_mt_hidden and env_mt_hidden
        end)
        string.upper = function() return "hijacked" end
        rawset(string, "lower", function() return "hijacked" end)
        math.floor = nil
        rawset(cata, "register_handler", function() error("hijacked cata") end)
        string_mt_hidden = getmetatable("") == false
        env_mt_hidden = getmetatable(_ENV) == false
        string = nil
    )", &err ) );
    INFO( err );

    REQUIRE( cata_lua::load_chunk_for_test( "test_iso_b", "iso_b.lua", R"(
        cata.register_handler("test.iso_b_handler", function(ctx) end)
        cata.register_query("test.iso_b_view", function(ctx)
            return string.upper("a") == "A" and string.lower("A") == "a"
                and ("b"):upper() == "B" and math.floor(2.5) == 2
        end)
    )", &err ) );
    INFO( err );
    CHECK( cata_lua::has_handler( "test.iso_b_handler" ) );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    CHECK( cata_lua::eval_condition( "test.iso_a_view", d, {}, &err ) );
    INFO( err );
    CHECK( cata_lua::eval_condition( "test.iso_b_view", d, {}, &err ) );
    INFO( err );
}

TEST_CASE( "cata_lua_on_loaded_runs_after_every_mod_script", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    // The consumer loads before the provider, so its top-level get_service() sees nil, but
    // its on_loaded callback runs after both scripts and finds the service.
    REQUIRE( cata_lua::load_mod_chunks_for_test( {
        {
            "test_onload_consumer", R"(
                local early = cata.get_service("test.onload_svc")
                cata.on_loaded(function()
                    local svc = cata.get_service("test.onload_svc")
                    cata.register_query("test.onload_result", function(ctx)
                        if early == nil and svc ~= nil then
                            return svc.value
                        end
                        return -1
                    end)
                end)
            )"
        },
        {
            "test_onload_provider", R"(
                cata.register_service("test.onload_svc", { value = 42 })
            )"
        }
    }, &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    CHECK( cata_lua::eval_math( "test.onload_result", d, {}, &err ) == Approx( 42.0 ) );

    // Outside a script load the call is refused rather than silently never run.
    err.clear();
    CHECK_FALSE( cata_lua::load_chunk_for_test( "test_onload_late", "late.lua", R"(
        cata.on_loaded(function() end)
    )", &err ) );
    CHECK( err.find( "while mod scripts load" ) != std::string::npos );

    // A failing callback names its mod and carries a traceback.
    err.clear();
    CHECK_FALSE( cata_lua::load_mod_chunks_for_test( {
        { "test_onload_bad", R"( cata.on_loaded(function() error("boom") end) )" }
    }, &err ) );
    CHECK( err.find( "test_onload_bad" ) != std::string::npos );
    CHECK( err.find( "boom" ) != std::string::npos );
    CHECK( err.find( "stack traceback:" ) != std::string::npos );
}

TEST_CASE( "cata_lua_errors_carry_a_traceback", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_traceback", "traceback.lua", R"(
        local function inner_frame()
            error("deep failure")
        end
        local function outer_frame()
            inner_frame()
        end
        cata.register_handler("test.traceback", function(ctx)
            outer_frame()
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    err.clear();
    CHECK_FALSE( cata_lua::run_handler( "test.traceback", d, {}, &err ) );
    CHECK( err.find( "deep failure" ) != std::string::npos );
    CHECK( err.find( "stack traceback:" ) != std::string::npos );
    CHECK( err.find( "inner_frame" ) != std::string::npos );
    CHECK( err.find( "outer_frame" ) != std::string::npos );
}

TEST_CASE( "cata_lua_cross_mod_duplicate_registration_warns", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_dup_a", "dup_a.lua", R"(
        cata.register_query("test.dup_name", function(ctx) return 1 end)
    )", &err ) );
    INFO( err );

    // The same mod registering the name again (a reload) stays silent.
    const std::string same_mod = capture_debugmsg_during( [&err]() {
        CHECK( cata_lua::load_chunk_for_test( "test_dup_a", "dup_a_again.lua", R"(
            cata.register_query("test.dup_name", function(ctx) return 2 end)
        )", &err ) );
    } );
    CHECK( same_mod.empty() );

    // Another mod taking the name warns, naming both mods, and the later one wins.
    const std::string other_mod = capture_debugmsg_during( [&err]() {
        CHECK( cata_lua::load_chunk_for_test( "test_dup_b", "dup_b.lua", R"(
            cata.register_query("test.dup_name", function(ctx) return 3 end)
        )", &err ) );
    } );
    CHECK( other_mod.find( "test.dup_name" ) != std::string::npos );
    CHECK( other_mod.find( "test_dup_a" ) != std::string::npos );
    CHECK( other_mod.find( "test_dup_b" ) != std::string::npos );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    CHECK( cata_lua::eval_math( "test.dup_name", d, {}, &err ) == Approx( 3.0 ) );
}

TEST_CASE( "cata_lua_integer_arguments_reject_fractions", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_int_args", "int_args.lua", R"(
        cata.register_handler("test.int_args", function(ctx)
            local frac_ok, frac_err = pcall(function() return ctx:one_in(2.5) end)
            local whole_ok = pcall(function() return ctx:rng_int(1, 2.0) end)
            return {
                frac_ok = frac_ok and 1 or 0,
                frac_err = tostring(frac_err),
                whole_ok = whole_ok and 1 or 0
            }
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    REQUIRE( cata_lua::run_handler( "test.int_args", d, {}, &err ) );
    INFO( err );
    CHECK( d.get_value( "frac_ok" ).dbl() == Approx( 0.0 ) );
    CHECK( d.get_value( "frac_err" ).str().find( "expected integer for n" ) != std::string::npos );
    CHECK( d.get_value( "whole_ok" ).dbl() == Approx( 1.0 ) );
}

TEST_CASE( "cata_lua_json_references_are_checked_against_registrations", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    cata_lua::note_json_reference( "test.ref_late_handler", cata_lua::ref_kind::handler );
    cata_lua::note_json_reference( "test.ref_late_query", cata_lua::ref_kind::query );
    const std::string missing = capture_debugmsg_during( []() {
        cata_lua::check_json_references();
    } );
    CHECK( missing.find( "test.ref_late_handler" ) != std::string::npos );
    CHECK( missing.find( "test.ref_late_query" ) != std::string::npos );

    // lua('literal') in a math expression is recorded at parse time.
    math_exp exp;
    REQUIRE( exp.parse( "lua('test.ref_late_math', 1)" ) );
    const std::string missing_math = capture_debugmsg_during( []() {
        cata_lua::check_json_references();
    } );
    CHECK( missing_math.find( "test.ref_late_math" ) != std::string::npos );

    // A handler name used where a query is expected is still reported.
    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_refs", "refs.lua", R"(
        cata.register_handler("test.ref_late_handler", function(ctx) end)
        cata.register_handler("test.ref_late_query", function(ctx) end)
        cata.register_query("test.ref_late_math", function(ctx, x) return x end)
    )", &err ) );
    INFO( err );
    const std::string wrong_kind = capture_debugmsg_during( []() {
        cata_lua::check_json_references();
    } );
    CHECK( wrong_kind.find( "test.ref_late_handler" ) == std::string::npos );
    CHECK( wrong_kind.find( "test.ref_late_math" ) == std::string::npos );
    CHECK( wrong_kind.find( "test.ref_late_query" ) != std::string::npos );
    CHECK( wrong_kind.find( "a handler of that name exists" ) != std::string::npos );

    // Once each name is registered as the right kind, nothing is reported.
    REQUIRE( cata_lua::load_chunk_for_test( "test_refs", "refs_fixed.lua", R"(
        cata.register_query("test.ref_late_query", function(ctx) return true end)
    )", &err ) );
    INFO( err );
    const std::string resolved = capture_debugmsg_during( []() {
        cata_lua::check_json_references();
    } );
    CHECK( resolved.empty() );
}

TEST_CASE( "cata_lua_eoc_roundtrip_and_context_channel", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_roundtrip", "roundtrip.lua", R"(
        cata.register_handler("test.roundtrip_action", function(ctx, args)
            local u = ctx:u()
            local sum = 0
            if args.nums then
                for i = 1, #args.nums do
                    sum = sum + args.nums[i]
                end
            end
            u:set_var("lua_seen_tag", args.tag or "none")
            ctx:set_context("direct_out", sum * 2)
            return {
                returned_sum = sum,
                echoed_ctx = ctx:get_context("incoming"),
                echoed_dyn = args.dyn
            }
        end)
        cata.register_query("test.roundtrip_query", function(ctx, args)
            local u = ctx:u()
            return u:get_var("lua_seen_tag") == args.expected
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    avatar &you = get_avatar();
    dialogue d( get_talker_for( you ), nullptr );
    d.set_value( "incoming", std::string( "hello" ) );

    // Direct run_lua effect writes both ctx:set_context() and return table onto `d`.
    run_json_effect( R"({
        "effect": [
            {
                "run_lua": "test.roundtrip_action",
                "args": {
                    "tag": "pilot",
                    "nums": [ 2, 3, 5 ],
                    "dyn": { "context_val": "incoming" }
                }
            }
        ]
    })", d );

    CHECK( you.get_value( "lua_seen_tag" ).str() == "pilot" );
    CHECK( d.get_value( "returned_sum" ).dbl() == Approx( 10.0 ) );
    CHECK( d.get_value( "direct_out" ).dbl() == Approx( 20.0 ) );
    CHECK( d.get_value( "echoed_ctx" ).str() == "hello" );
    CHECK( d.get_value( "echoed_dyn" ).str() == "hello" );

    // End-to-end finalized EoC: run_lua feeds context vars into a subsequent math effect.
    static const effect_on_condition_id EOC_LUA_TEST_ROUNDTRIP( "EOC_LUA_TEST_ROUNDTRIP" );
    REQUIRE( EOC_LUA_TEST_ROUNDTRIP->activate( d ) );
    CHECK( you.get_value( "after_lua_sum" ).dbl() == Approx( 30.0 ) );
    CHECK( eval_json_cond( R"({ "lua": "test.roundtrip_query", "args": { "expected": "pilot" } })",
                           d ) );
}

TEST_CASE( "cata_lua_query_purity_and_expired_handles", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_safety", "safety.lua", R"(
        local stashed_ctx = nil
        local stashed_u = nil

        cata.register_handler("test.stash_handles", function(ctx)
            stashed_ctx = ctx
            stashed_u = ctx:u()
        end)
        cata.register_handler("test.use_stashed_ctx", function(ctx)
            return { v = stashed_ctx:get_context("x") }
        end)
        cata.register_handler("test.use_stashed_u", function(ctx)
            return { v = stashed_u:get_var("x") }
        end)

        cata.register_query("test.query_mutate_ctx", function(ctx)
            ctx:set_context("bad", 1)
            return true
        end)
        cata.register_query("test.query_mutate_u", function(ctx)
            ctx:u():set_var("bad", 1)
            return true
        end)
        cata.register_query("test.query_rng", function(ctx)
            return ctx:rng_int(1, 10)
        end)
        cata.register_query("test.query_run_eoc", function(ctx)
            ctx:run_eoc("EOC_NONEXISTENT")
            return true
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );

    SECTION( "callback-scoped handles expire immediately after return" ) {
        REQUIRE( cata_lua::run_handler( "test.stash_handles", d, {}, &err ) );

        err.clear();
        CHECK_FALSE( cata_lua::run_handler( "test.use_stashed_ctx", d, {}, &err ) );
        CHECK( err.find( "expired" ) != std::string::npos );

        err.clear();
        CHECK_FALSE( cata_lua::run_handler( "test.use_stashed_u", d, {}, &err ) );
        CHECK( err.find( "expired" ) != std::string::npos );
    }

    SECTION( "query context blocks mutations, eoc.run, and gameplay rng" ) {
        err.clear();
        CHECK_FALSE( cata_lua::eval_condition( "test.query_mutate_ctx", d, {}, &err ) );
        CHECK( err.find( "query context" ) != std::string::npos );

        err.clear();
        CHECK_FALSE( cata_lua::eval_condition( "test.query_mutate_u", d, {}, &err ) );
        CHECK( err.find( "query context" ) != std::string::npos );

        err.clear();
        CHECK( cata_lua::eval_math( "test.query_rng", d, {}, &err ) == Approx( 0.0 ) );
        CHECK( err.find( "query context" ) != std::string::npos );

        err.clear();
        CHECK_FALSE( cata_lua::eval_condition( "test.query_run_eoc", d, {}, &err ) );
        CHECK( err.find( "query context" ) != std::string::npos );
    }
}

TEST_CASE( "cata_lua_resource_limits_and_recursion_guard", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_limits", "limits.lua", R"(
        cata.register_handler("test.infinite_loop", function(ctx)
            while true do end
        end)
        cata.register_handler("test.memory_hog", function(ctx)
            local t = {}
            local chunk = string.rep("x", 65536)
            for i = 1, 10000 do
                t[i] = chunk .. tostring(i)
            end
        end)
        cata.register_handler("test.ping_pong", function(ctx)
            ctx:run_eoc("EOC_LUA_TEST_DEPTH_PING")
        end)
        cata.register_query("test.ping_pong_cond", function(ctx)
            return ctx:test_eoc("EOC_LUA_TEST_DEPTH_COND")
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );

    SECTION( "instruction hook interrupts runaway loops" ) {
        const int saved_limit = cata_lua::instruction_limit();
        on_out_of_scope restore( [saved_limit]() {
            cata_lua::set_instruction_limit( saved_limit );
        } );
        cata_lua::set_instruction_limit( 5000 );

        err.clear();
        CHECK_FALSE( cata_lua::run_handler( "test.infinite_loop", d, {}, &err ) );
        CHECK( err.find( "instruction limit" ) != std::string::npos );
    }

    SECTION( "memory allocator cap aborts runaway allocations cleanly" ) {
        const std::size_t saved_mem = cata_lua::memory_limit_bytes();
        on_out_of_scope restore( [saved_mem]() {
            cata_lua::set_memory_limit_bytes( saved_mem );
        } );
        cata_lua::set_memory_limit_bytes( cata_lua::memory_used_bytes() + 512U * 1024U );

        err.clear();
        CHECK_FALSE( cata_lua::run_handler( "test.memory_hog", d, {}, &err ) );
        CHECK_FALSE( err.empty() );
    }

    SECTION( "ctx:run_eoc returns child context writes explicitly" ) {
        REQUIRE( cata_lua::load_chunk_for_test( "test_limits", "out_ctx.lua", R"(
            cata.register_handler("test.call_out_ctx", function(ctx)
                local ok, out = ctx:run_eoc("EOC_LUA_TEST_OUT_CTX", { input = 21 })
                return { ran = ok and 1 or 0, doubled = out.doubled or -1 }
            end)
        )", &err ) );
        REQUIRE( cata_lua::run_handler( "test.call_out_ctx", d, {}, &err ) );
        CHECK( d.get_value( "ran" ).dbl() == Approx( 1.0 ) );
        CHECK( d.get_value( "doubled" ).dbl() == Approx( 42.0 ) );
    }

    SECTION( "shared depth guard aborts cross-language action and condition cycles" ) {
        const int saved_depth = cata_lua::depth_guard::max_depth();
        on_out_of_scope restore( [saved_depth]() {
            cata_lua::depth_guard::set_max_depth( saved_depth );
        } );
        cata_lua::depth_guard::set_max_depth( 8 );

        const std::string action_dbg = capture_debugmsg_during( [&d]() {
            static const effect_on_condition_id EOC_LUA_TEST_DEPTH_PING( "EOC_LUA_TEST_DEPTH_PING" );
            EOC_LUA_TEST_DEPTH_PING->activate( d );
        } );
        CHECK( action_dbg.find( "maximum recursion depth" ) != std::string::npos );
        CHECK( cata_lua::depth_guard::current_depth() == 0 );

        const std::string cond_dbg = capture_debugmsg_during( [&d]() {
            static const effect_on_condition_id EOC_LUA_TEST_DEPTH_COND( "EOC_LUA_TEST_DEPTH_COND" );
            CHECK_FALSE( EOC_LUA_TEST_DEPTH_COND->test_condition( d ) );
        } );
        CHECK( cond_dbg.find( "maximum recursion depth" ) != std::string::npos );
        CHECK( cata_lua::depth_guard::current_depth() == 0 );
    }
    CHECK( cata_lua::depth_guard::current_depth() == 0 );
}

TEST_CASE( "cata_lua_default_depth_limit_allows_deep_eoc_chains", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }
    REQUIRE( cata_lua::depth_guard::max_depth() == cata_lua::depth_guard::default_max_depth );

    static const effect_on_condition_id EOC_LUA_TEST_DEPTH_COUNTDOWN(
        "EOC_LUA_TEST_DEPTH_COUNTDOWN" );
    clear_avatar();
    avatar &you = get_avatar();
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "a JSON EoC recursing 250 deep completes" ) {
        you.set_value( "depth_countdown", diag_value{ 250.0 } );
        CHECK( EOC_LUA_TEST_DEPTH_COUNTDOWN->activate( d ) );
        CHECK( you.get_value( "depth_countdown" ).dbl() == Approx( 0.0 ) );
        CHECK( cata_lua::depth_guard::current_depth() == 0 );
    }

    SECTION( "a JSON EoC recursing past the limit stops with a debugmsg" ) {
        you.set_value( "depth_countdown", diag_value{ 300.0 } );
        const std::string dbg = capture_debugmsg_during( [&d]() {
            EOC_LUA_TEST_DEPTH_COUNTDOWN->activate( d );
        } );
        CHECK( dbg.find( "maximum recursion depth" ) != std::string::npos );
        CHECK( you.get_value( "depth_countdown" ).dbl() > 0.0 );
        CHECK( cata_lua::depth_guard::current_depth() == 0 );
    }

    SECTION( "an EoC/Lua chain 120 rounds deep completes" ) {
        std::string err;
        REQUIRE( cata_lua::load_chunk_for_test( "test_depth", "depth.lua", R"(
            cata.register_handler("test.mixed_countdown", function(ctx, args)
                local n = args.n or 0
                if n > 0 then
                    local ok = ctx:run_eoc("EOC_LUA_TEST_MIXED_COUNTDOWN", { n = n - 1 })
                    if not ok then
                        error("run_eoc failed at " .. n)
                    end
                else
                    ctx:u():set_var("mixed_bottom", 1)
                end
            end)
        )", &err ) );
        INFO( err );
        const cata_lua::arg_map args = { { "n", diag_value{ 120.0 } } };
        CHECK( cata_lua::run_handler( "test.mixed_countdown", d, args, &err ) );
        INFO( err );
        CHECK( you.get_value( "mixed_bottom" ).dbl() == Approx( 1.0 ) );
        CHECK( cata_lua::depth_guard::current_depth() == 0 );
    }
}

// The per-item recursive count loops were replaced with closed forms so they cannot reach the
// depth limit.  Runs with --mods=mindovermatter and/or --mods=magiclysm.
TEST_CASE( "item_count_amend_eocs_are_closed_form", "[lua][mindovermatter][magiclysm]" )
{
    static const effect_on_condition_id EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_AMMEND_ITEM_COUNT(
        "EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_AMMEND_ITEM_COUNT" );
    static const effect_on_condition_id EOC_CONJURE_UPS_EFFECT_AMMEND_ITEM_COUNT(
        "EOC_CONJURE_UPS_EFFECT_AMMEND_ITEM_COUNT" );
    const std::vector<std::tuple<effect_on_condition_id, std::string, std::string>> cases = {
        { EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_AMMEND_ITEM_COUNT, "electrokin_personal_battery_item_count", "electrokin_personal_battery_power_count" },
        { EOC_CONJURE_UPS_EFFECT_AMMEND_ITEM_COUNT, "technomancer_conjure_ups_item_count", "technomancer_conjure_ups_powering" },
    };
    clear_avatar();
    avatar &you = get_avatar();
    for( const auto &[eoc, item_var, power_var] : cases ) {
        if( !eoc.is_valid() ) {
            continue;
        }
        CAPTURE( eoc.str() );
        dialogue d( get_talker_for( you ), nullptr );
        // 1,000 uncharged items is far past the depth limit for the old one-per-level loop.
        you.set_value( item_var, diag_value{ 1000.0 } );
        you.set_value( power_var, diag_value{ 7.5 } );
        CHECK( eoc->activate( d ) );
        CHECK( you.get_value( item_var ).dbl() == Approx( 7.0 ) );

        // Already within budget: the condition fails and the count is left alone.
        you.set_value( item_var, diag_value{ 3.0 } );
        CHECK_FALSE( eoc->activate( d ) );
        CHECK( you.get_value( item_var ).dbl() == Approx( 3.0 ) );
    }
}

// Mind Over Matter Stage 1 pilot verification (runs with --mods=mindovermatter).
TEST_CASE( "mom_nether_attunement_lua_pilot_parity_and_extensibility",
           "[lua][mindovermatter][psionics]" )
{
    static const jmath_func_id psionic_power_success_formula_modifiers(
        "psionic_power_success_formula_modifiers" );
    if( !psionic_power_success_formula_modifiers.is_valid() || !cata_lua::is_enabled() ) {
        return;
    }

    static const bionic_id bio_psi_feedback_shunt( "bio_psi_feedback_shunt" );
    static const efftype_id effect_bleed( "bleed" );
    static const efftype_id effect_noetic_resilience( "effect_noetic_resilience" );
    static const efftype_id effect_psi_nether_attention( "psi_nether_attention" );
    static const efftype_id effect_psionic_overload( "psionic_overload" );
    static const effect_on_condition_id EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST(
        "EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST" );
    static const effect_on_condition_id EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES(
        "EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES" );
    static const trait_id trait_PSI_TORRENTIAL_CHANNELING_active(
        "PSI_TORRENTIAL_CHANNELING_active" );
    static const vitamin_id vitamin_psionic_drain( "vitamin_psionic_drain" );

    REQUIRE( cata_lua::has_query( "mom.nether_power_scaling" ) );
    REQUIRE( cata_lua::has_query( "mom.nether_attunement.chance" ) );
    REQUIRE( cata_lua::has_query( "mom.nether_attunement.has_eligible" ) );
    REQUIRE( cata_lua::has_handler( "mom.nether_attunement.roll_consequence" ) );
    REQUIRE( cata_lua::has_handler( "mom.nether_attunement.check_consequence" ) );

    on_out_of_scope reset_avatar( []() {
        clear_avatar();
        clear_map();
    } );
    clear_avatar();
    avatar &you = get_avatar();
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "power scaling query matches the original 2x14-case switch table" ) {
        you.vitamin_set( vitamin_psionic_drain, 0 );
        CHECK( eval_math_u( "lua('mom.nether_power_scaling')", d ) == Approx( 0.75 ) );

        you.vitamin_set( vitamin_psionic_drain, 14 );
        CHECK( eval_math_u( "lua('mom.nether_power_scaling')", d ) == Approx( 0.75 ) );

        you.vitamin_set( vitamin_psionic_drain, 15 );
        CHECK( eval_math_u( "lua('mom.nether_power_scaling')", d ) == Approx( 1.0 ) );

        you.vitamin_set( vitamin_psionic_drain, 40 );
        CHECK( eval_math_u( "lua('mom.nether_power_scaling')", d ) == Approx( 1.04 ) );

        you.vitamin_set( vitamin_psionic_drain, 245 );
        CHECK( eval_math_u( "lua('mom.nether_power_scaling')", d ) == Approx( 4.0 ) );

        you.set_mutation( trait_PSI_TORRENTIAL_CHANNELING_active );
        CHECK( eval_math_u( "lua('mom.nether_power_scaling')", d ) == Approx( 6.5 ) );

        you.vitamin_set( vitamin_psionic_drain, 155 );
        EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST->activate( d );
        CHECK( you.get_value( "nether_attunement_power_scaling" ).dbl() == Approx( 2.6 ) );

        you.add_effect( effect_noetic_resilience, 1_hours );
        CHECK( eval_math_u( "lua('mom.nether_power_scaling')", d ) == Approx( 1.05 ) );
        static const effect_on_condition_id EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST_2(
            "EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST_2" );
        EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST_2->activate( d );
        CHECK( you.get_value( "nether_attunement_power_scaling" ).dbl() == Approx( 1.05 ) );
    }

    SECTION( "consequence eligibility and chance formulas match exact original bands" ) {
        you.vitamin_set( vitamin_psionic_drain, 10 );
        you.set_value( "latest_channeled_power_difficulty", 5 );
        CHECK_FALSE( eval_json_cond( R"({ "lua": "mom.nether_attunement.has_eligible" })", d ) );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'headache')", d ) == Approx( -1.0 ) );

        // At drain=100, diff=5:
        // headache: clamp(100-60,0,100) + clamp((100-160)*2.5,0,375) + 25 + 5 = 40 + 0 + 25 + 5 = 70
        // (and headache does NOT add torrential influence)
        you.vitamin_set( vitamin_psionic_drain, 100 );
        CHECK( eval_json_cond( R"({ "lua": "mom.nether_attunement.has_eligible" })", d ) );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'headache')", d ) == Approx( 70.0 ) );
        you.set_mutation( trait_PSI_TORRENTIAL_CHANNELING_active );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'headache')", d ) == Approx( 70.0 ) );

        // nosebleed at drain=100, diff=5, torrential active:
        // clamp((100-60)*1.25,0,112.5)=50 + 0 + 25 + 10 + clamp(100/2,0,50)=50 => 135
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'nosebleed')", d ) == Approx( 135.0 ) );

        // school-gated force_wave requires TELEKINETIC context and drain >= 125
        you.vitamin_set( vitamin_psionic_drain, 130 );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'force_wave')", d ) == Approx( -1.0 ) );
        d.set_value( "school", std::string( "TELEKINETIC" ) );
        // clamp(130*1.5 - 160, 0, 67.5) = 35 + 0 + 25 + 30 + (50 + 30) = 170
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'force_wave')", d ) == Approx( 170.0 ) );

        // rift requires drain >= 235 AND (psi_nether_attention OR effect_nether_attunement_raiser)
        you.vitamin_set( vitamin_psionic_drain, 240 );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'rift')", d ) == Approx( -1.0 ) );
        you.add_effect( effect_psi_nether_attention, 1_hours );
        // clamp(240-235,0,15)=5 + 25 + 20 + (50 + 100 + 80) = 280
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'rift')", d ) == Approx( 280.0 ) );
    }

    SECTION( "pyrokinetic fog and hallucinations follow their original JSON formulas" ) {
        static const efftype_id effect_hallu( "hallu" );
        static const efftype_id effect_nether_attunement_pyrokinetic_fog(
            "effect_nether_attunement_pyrokinetic_fog" );
        static const effect_on_condition_id EOC_NETHER_CONSEQUENCE_HALLUCINATIONS(
            "EOC_NETHER_CONSEQUENCE_HALLUCINATIONS" );
        static const effect_on_condition_id EOC_NETHER_CONSEQUENCE_PYROKINETIC_FOG(
            "EOC_NETHER_CONSEQUENCE_PYROKINETIC_FOG" );
        // The chance expressions of the retired EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FOG and
        // EOC_NETHER_EFFECT_CHECK_HALLUCINATIONS, which were never in the weighted list.
        const std::string fog_json =
            "( clamp( (u_vitamin('vitamin_psionic_drain') - 120), 0, 70) + "
            "clamp( ( (u_vitamin('vitamin_psionic_drain') - 190) * 2.5 ), 0, 375) + "
            "(nether_attune_difficulty_scaler(u_latest_channeled_power_difficulty)) + 10) + "
            "nether_attune_torrential_channeling_influence()";
        const std::string hallu_json =
            "( clamp( ( u_vitamin('vitamin_psionic_drain')  - 160), 0, 50) + "
            "clamp( ( (u_vitamin('vitamin_psionic_drain') - 210) * 3.5 ), 0, 160) + "
            "(nether_attune_difficulty_scaler(u_latest_channeled_power_difficulty)) + 10) + "
            "nether_attune_torrential_channeling_influence()";
        you.set_value( "latest_channeled_power_difficulty", 5 );

        // Fog needs a Pyrokinetic power and drain >= 85; Hallucinations needs drain >= 125.
        you.vitamin_set( vitamin_psionic_drain, 84 );
        d.set_value( "school", std::string( "PYROKINETIC" ) );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'pyrokinetic_fog')", d ) ==
               Approx( -1.0 ) );
        you.vitamin_set( vitamin_psionic_drain, 124 );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'hallucinations')", d ) ==
               Approx( -1.0 ) );
        d.set_value( "school", std::string( "TELEKINETIC" ) );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'pyrokinetic_fog')", d ) ==
               Approx( -1.0 ) );

        // drain 200, difficulty 5: fog 70 + 25 + 25 + 10 = 130.
        you.vitamin_set( vitamin_psionic_drain, 200 );
        d.set_value( "school", std::string( "PYROKINETIC" ) );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'pyrokinetic_fog')", d ) ==
               Approx( 130.0 ) );
        // drain 230, difficulty 5: hallucinations 50 + 70 + 25 + 10 = 155.
        you.vitamin_set( vitamin_psionic_drain, 230 );
        CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'hallucinations')", d ) ==
               Approx( 155.0 ) );

        for( const bool torrential : {
                 false, true
             } ) {
            if( torrential ) {
                you.set_mutation( trait_PSI_TORRENTIAL_CHANNELING_active );
            }
            for( const int drain : {
                     125, 150, 190, 210, 230, 250
                 } ) {
                CAPTURE( torrential, drain );
                you.vitamin_set( vitamin_psionic_drain, drain );
                CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'pyrokinetic_fog')", d ) ==
                       Approx( eval_math_u( fog_json, d ) ) );
                CHECK( eval_math_u( "lua('mom.nether_attunement.chance', 'hallucinations')", d ) ==
                       Approx( eval_math_u( hallu_json, d ) ) );
            }
        }

        // Fog lasts 4 minutes, hallucinations 90 seconds, per point of rng( drain / 2, drain * 2 ).
        you.vitamin_set( vitamin_psionic_drain, 100 );
        // Adding hallu processes it once, and at full symptoms that stores -2 perception,
        // -1 intelligence, -2 dexterity and -1 strength in the character's hardcoded-effect
        // bonuses.  clear_avatar() leaves those alone and Character::reset() reapplies
        // them, cutting sight range and crafting speed in later tests until effects are
        // processed again.  The fog effect also emits fd_fog around the avatar.
        on_out_of_scope clear_backlashes( [&you]() {
            you.remove_effect( effect_nether_attunement_pyrokinetic_fog );
            you.remove_effect( effect_hallu );
            you.process_effects();
            clear_fields( 0 );
        } );
        EOC_NETHER_CONSEQUENCE_PYROKINETIC_FOG->activate( d );
        REQUIRE( you.has_effect( effect_nether_attunement_pyrokinetic_fog ) );
        const time_duration fog = you.get_effect_dur( effect_nether_attunement_pyrokinetic_fog );
        CHECK( fog >= 4_minutes * 50 );
        CHECK( fog <= 4_minutes * 200 );
        EOC_NETHER_CONSEQUENCE_HALLUCINATIONS->activate( d );
        REQUIRE( you.has_effect( effect_hallu ) );
        const time_duration hallu = you.get_effect_dur( effect_hallu );
        CHECK( hallu >= 90_seconds * 50 );
        CHECK( hallu <= 6_hours );
    }

    SECTION( "weighted roll runs in O(N) without recursion and interceptors compose across mods" ) {
        you.vitamin_set( vitamin_psionic_drain, 30 );
        you.set_value( "latest_channeled_power_difficulty", 40 );
        you.set_max_power_level( 200_kJ );
        you.set_power_level( 200_kJ );
        give_and_activate_bionic( you, bio_psi_feedback_shunt );
        you.set_power_level( 100_kJ );

        // Dispatch via EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES: Feedback Shunt intercepts.
        CHECK( EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES->activate( d ) );
        CHECK( cata_lua::depth_guard::current_depth() == 0 );

        // Register a higher-priority custom interceptor from a hypothetical second mod
        // and confirm it preempts Feedback Shunt with zero JSON overrides.
        std::string err;
        REQUIRE( cata_lua::load_chunk_for_test( "test_arcana_ward", "ward.lua", R"(
            local nether = cata.get_service("mom.nether_attunement")
            nether.register_interceptor("test.arcana_ward", 10, function(ctx, entry)
                ctx:u():set_var("ward_intercepted_id", entry.id)
                return true
            end)
        )", &err ) );
        on_out_of_scope cleanup( []() {
            std::string e;
            cata_lua::load_chunk_for_test( "test_arcana_ward", "unward.lua", R"(
                local nether = cata.get_service("mom.nether_attunement")
                nether.unregister_interceptor("test.arcana_ward")
            )", &e );
        } );

        you.set_power_level( 100_kJ );
        const cata_lua::arg_map headache_args = { { "id", diag_value{ std::string( "headache" ) } } };
        REQUIRE( cata_lua::run_handler( "mom.nether_attunement.check_consequence", d, headache_args ) );
        CHECK( you.get_value( "ward_intercepted_id" ).str() == "headache" );
        CHECK( units::to_kilojoule( you.get_power_level() ) == 100 );
        CHECK_FALSE( you.has_effect( effect_psionic_overload ) );
        CHECK_FALSE( you.has_effect( effect_bleed ) );
    }
}

TEST_CASE( "cata_lua_on_event_runs_after_event_eocs_with_every_field", "[lua][eoc]" )
{
    if( !cata_lua::is_enabled() ) {
        CHECK_FALSE( cata_lua::has_event_handler( event_type::character_casts_spell ) );
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::remove_event_handlers_for_test( "test_lua_events" );
    } );
    // A loaded mod (Magiclysm's spell combinations, Xedra Evolved's feeding ledger) may already
    // handle these events.
    const bool casts_handled_by_mods =
        cata_lua::has_event_handler( event_type::character_casts_spell );
    const bool eats_handled_by_mods =
        cata_lua::has_event_handler( event_type::character_eats_item );

    std::string err;
    REQUIRE( cata_lua::load_mod_chunks_for_test( {
        {
            "test_lua_events", R"(
                cata.on_event("character_casts_spell", function(ctx, ev)
                    ctx:set_global("lua_ev_calls", (ctx:get_global("lua_ev_calls") or 0) + 1)
                    ctx:set_global("lua_ev_spell", ev.spell)
                    ctx:set_global("lua_ev_school", ev.school)
                    ctx:set_global("lua_ev_difficulty", ev.difficulty)
                    ctx:set_global("lua_ev_ints", (math.type(ev.difficulty) == "integer"
                        and math.type(ev.character) == "integer") and 1 or 0)
                    ctx:set_global("lua_ev_character", ev.character)
                    ctx:set_global("lua_ev_target", ev.target.x .. "," .. ev.target.y .. "," .. ev.target.z)
                    -- EOC_spell_event_test copies the spell id into key1 before Lua runs.
                    ctx:set_global("lua_ev_saw_eoc", ctx:get_global("key1") == ev.spell and 1 or 0)
                    ctx:set_global("lua_ev_eoc_difficulty", ctx:get_global("key3"))
                    ctx:set_global("lua_ev_context_spell", ctx:get_context("spell"))
                    ctx:set_global("lua_ev_has_alpha", ctx:has_alpha() and 1 or 0)
                    ctx:set_global("lua_ev_readonly", pcall(function() ev.spell = "x" end) and 0 or 1)
                end)
            )"
        }
    }, &err ) );
    INFO( err );
    CHECK( cata_lua::has_event_handler( event_type::character_casts_spell ) );
    // Registering one event leaves the others as they were.
    CHECK( cata_lua::has_event_handler( event_type::character_eats_item ) == eats_handled_by_mods );

    clear_avatar();
    clear_map();
    global_variables &globvars = get_globals();
    globvars.clear_global_values();

    avatar &you = get_avatar();
    spell temp_spell( spell_test_eoc_spell );
    temp_spell.set_level( you, 5 );
    const tripoint_bub_ms target = you.pos_bub();
    temp_spell.cast_spell_effect( you, target );

    const tripoint_abs_ms abs_target = get_map().get_abs( target );
    CHECK( globvars.get_global_value( "lua_ev_calls" ) == 1 );
    CHECK( globvars.get_global_value( "lua_ev_spell" ) == "test_eoc_spell" );
    CHECK( globvars.get_global_value( "lua_ev_school" ) == "test_trait" );
    CHECK( globvars.get_global_value( "lua_ev_difficulty" ).dbl() ==
           globvars.get_global_value( "lua_ev_eoc_difficulty" ).dbl() );
    CHECK( globvars.get_global_value( "lua_ev_ints" ) == 1 );
    CHECK( globvars.get_global_value( "lua_ev_character" ) == you.getID().get_value() );
    CHECK( globvars.get_global_value( "lua_ev_target" ) ==
           string_format( "%d,%d,%d", abs_target.x(), abs_target.y(), abs_target.z() ) );
    CHECK( globvars.get_global_value( "lua_ev_saw_eoc" ) == 1 );
    CHECK( globvars.get_global_value( "lua_ev_context_spell" ) == "test_eoc_spell" );
    CHECK( globvars.get_global_value( "lua_ev_has_alpha" ) == 1 );
    CHECK( globvars.get_global_value( "lua_ev_readonly" ) == 1 );

    // An event that names only an unregistered character (a casterless cast) is skipped, as
    // EVENT EoCs skip it.
    globvars.clear_global_values();
    get_event_bus().send<event_type::character_casts_spell>( character_id( -1 ),
            spell_test_eoc_spell, trait_id( "test_trait" ), 0, 0, 0, 0, tripoint::zero );
    CHECK_FALSE( globvars.maybe_get_global_value( "lua_ev_calls" ) );
    CHECK_FALSE( globvars.maybe_get_global_value( "key1" ) );

    cata_lua::remove_event_handlers_for_test( "test_lua_events" );
    CHECK( cata_lua::has_event_handler( event_type::character_casts_spell ) == casts_handled_by_mods );
    temp_spell.cast_spell_effect( you, target );
    CHECK_FALSE( globvars.maybe_get_global_value( "lua_ev_calls" ) );
}

TEST_CASE( "cata_lua_on_event_registration_errors", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::remove_event_handlers_for_test( "test_lua_event_errors" );
    } );
    const bool casts_handled_by_mods =
        cata_lua::has_event_handler( event_type::character_casts_spell );

    // An unknown event name fails the script load, naming the mod, the event and the line.
    std::string err;
    CHECK_FALSE( cata_lua::load_mod_chunks_for_test( {
        {
            "test_lua_event_errors", R"(
                local unused = 0
                cata.on_event("not_an_event_type", function(ctx, ev) end)
            )"
        }
    }, &err ) );
    CHECK( err.find( "not_an_event_type" ) != std::string::npos );
    CHECK( err.find( "test_lua_event_errors" ) != std::string::npos );
    CHECK( err.find( ":3:" ) != std::string::npos );

    // Registration after scripts have loaded is refused.
    err.clear();
    CHECK_FALSE( cata_lua::load_chunk_for_test( "test_lua_event_errors", "late.lua", R"(
        cata.on_event("character_casts_spell", function(ctx, ev) end)
    )", &err ) );
    CHECK( err.find( "only be called while mod scripts load" ) != std::string::npos );
    CHECK( cata_lua::has_event_handler( event_type::character_casts_spell ) == casts_handled_by_mods );
}

TEST_CASE( "cata_lua_failing_event_handler_is_disabled_after_one_report", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::remove_event_handlers_for_test( "test_lua_event_fail" );
        cata_lua::remove_event_handlers_for_test( "test_lua_event_ok" );
    } );

    std::string err;
    REQUIRE( cata_lua::load_mod_chunks_for_test( {
        {
            "test_lua_event_fail", R"(
                cata.on_event("character_casts_spell", function(ctx, ev)
                    error("broken handler")
                end)
            )"
        },
        {
            "test_lua_event_ok", R"(
                cata.on_event("character_casts_spell", function(ctx, ev)
                    ctx:set_global("lua_ok_calls", (ctx:get_global("lua_ok_calls") or 0) + 1)
                end)
            )"
        }
    }, &err ) );
    INFO( err );

    clear_avatar();
    global_variables &globvars = get_globals();
    globvars.clear_global_values();
    avatar &you = get_avatar();
    spell temp_spell( spell_test_eoc_spell );

    const std::string first = capture_debugmsg_during( [&]() {
        temp_spell.cast_spell_effect( you, you.pos_bub() );
    } );
    CHECK( first.find( "broken handler" ) != std::string::npos );
    CHECK( first.find( "test_lua_event_fail" ) != std::string::npos );
    CHECK( first.find( "disabled" ) != std::string::npos );

    // The broken handler stays silent from now on; the other mod's handler keeps running.
    const std::string second = capture_debugmsg_during( [&]() {
        temp_spell.cast_spell_effect( you, you.pos_bub() );
    } );
    CHECK( second.empty() );
    CHECK( globvars.get_global_value( "lua_ok_calls" ) == 2 );
    CHECK( cata_lua::has_event_handler( event_type::character_casts_spell ) );
}

TEST_CASE( "cata_lua_turn_and_add_msg", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_turn_msg", "turn_msg.lua", R"(
        cata.register_handler("test.turn_and_msg", function(ctx, args)
            ctx:add_msg("Lua says hello.", "good")
            local ok = pcall(function() ctx:add_msg("x", "loud") end)
            return { turn = cata.turn(), turn_is_int = math.type(cata.turn()) == "integer" and 1 or 0,
                     bad_type_refused = ok and 0 or 1 }
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    Messages::clear_messages();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    REQUIRE( cata_lua::run_handler( "test.turn_and_msg", d, {}, &err ) );
    CHECK( d.get_value( "turn" ).dbl() ==
           Approx( static_cast<double>( to_turns<int>( calendar::turn - calendar::turn_zero ) ) ) );
    CHECK( d.get_value( "turn_is_int" ) == 1 );
    CHECK( d.get_value( "bad_type_refused" ) == 1 );
    const std::vector<std::pair<std::string, std::string>> msgs = Messages::recent_messages( 1 );
    REQUIRE( msgs.size() == 1 );
    CHECK( msgs[0].second == "Lua says hello." );
}

TEST_CASE( "cata_lua_store_round_trips_through_the_save", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        load_saved_state_json( "{}" );
    } );

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_store", "store.lua", R"(
        local kept = cata.store
        cata.register_handler("test.store_fill", function(ctx)
            local s = cata.store
            s.count = 3
            s.ratio = 0.25
            s.big = 9007199254740993
            s.neg = -42
            s.flag = true
            s.off = false
            s.name = 'He said "hi" \\ \u{FC}'
            s.list = { 1, 2.5, "three", { nested = true } }
            s.map = { a = { b = { c = "deep" } } }
            s.empty = {}
        end)
        cata.register_query("test.store_check", function(ctx)
            local s = cata.store
            return s.count == 3 and math.type(s.count) == "integer"
                and s.ratio == 0.25 and math.type(s.ratio) == "float"
                and s.big == 9007199254740993 and math.type(s.big) == "integer"
                and s.neg == -42 and s.flag == true and s.off == false
                and s.name == 'He said "hi" \\ \u{FC}'
                and #s.list == 4 and s.list[1] == 1 and s.list[2] == 2.5
                and s.list[3] == "three" and s.list[4].nested == true
                and s.map.a.b.c == "deep" and type(s.empty) == "table" and next(s.empty) == nil
        end)
        cata.register_query("test.store_is_empty", function(ctx)
            return next(cata.store) == nil
        end)
        cata.register_query("test.store_same_table", function(ctx)
            return kept == cata.store
        end)
        cata.register_query("test.store_field_is_read_only", function(ctx)
            return not pcall(function() cata.store = {} end)
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    CHECK( cata_lua::eval_condition( "test.store_field_is_read_only", d, {}, &err ) );
    REQUIRE( cata_lua::run_handler( "test.store_fill", d, {}, &err ) );
    const std::string saved = saved_state_json();
    CHECK( saved.find( "\"test_lua_store\"" ) != std::string::npos );

    // The real save writes the same state, and the pretty-printed file stays valid JSON.
    {
        std::ostringstream save;
        g->serialize_json( save );
        JsonValue save_value = json_loader::from_string( save.str() );
        JsonObject save_obj = save_value.get_object();
        save_obj.allow_omitted_members();
        JsonObject lua_state = save_obj.get_object( "lua_state" );
        lua_state.allow_omitted_members();
        JsonObject store = lua_state.get_object( "test_lua_store" );
        store.allow_omitted_members();
        CHECK( store.get_int( "count" ) == 3 );
        CHECK( store.get_object( "map" ).get_object( "a" ).get_object( "b" ).get_string( "c" ) == "deep" );
    }

    // A save without "lua_state" (any save from before this change) leaves every store empty.
    load_saved_state_json( "{}" );
    CHECK( cata_lua::eval_condition( "test.store_is_empty", d, {}, &err ) );
    CHECK( saved_state_json() == "{}" );

    // Loading refills the same table the script holds, with every value and type intact.
    load_saved_state_json( saved );
    CHECK( cata_lua::eval_condition( "test.store_check", d, {}, &err ) );
    INFO( err );
    CHECK( cata_lua::eval_condition( "test.store_same_table", d, {}, &err ) );
    CHECK( saved_state_json() == saved );

    // State for a mod that is not loaded is written back unchanged.
    load_saved_state_json(
        R"({ "lua_state": { "test_not_loaded": { "x": [ 1, 2.5, "y" ], "z": { "w": false } } } })" );
    CHECK( cata_lua::eval_condition( "test.store_is_empty", d, {}, &err ) );
    JsonValue written = json_loader::from_string( saved_state_json() );
    JsonObject written_obj = written.get_object();
    JsonObject other = written_obj.get_object( "lua_state" ).get_object( "test_not_loaded" );
    other.allow_omitted_members();
    JsonArray x = other.get_array( "x" );
    REQUIRE( x.size() == 3 );
    CHECK( x.get_int( 0 ) == 1 );
    CHECK( x.get_float( 1 ) == Approx( 2.5 ) );
    CHECK( x.get_string( 2 ) == "y" );
    CHECK_FALSE( other.get_object( "z" ).get_bool( "w" ) );
}

TEST_CASE( "cata_lua_store_refuses_values_it_cannot_save", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        load_saved_state_json( "{}" );
    } );

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_store_bad", "store_bad.lua", R"(
        cata.register_handler("test.store_good", function(ctx)
            cata.store.bad = nil
            cata.store.good = 7
        end)
        cata.register_handler("test.store_bad", function(ctx, args)
            local kind = args.kind
            if kind == "function" then
                cata.store.bad = { inner = function() end }
            elseif kind == "cycle" then
                local t = {}
                t.self = t
                cata.store.bad = t
            elseif kind == "mixed" then
                cata.store.bad = { 1, x = 2 }
            elseif kind == "gap" then
                cata.store.bad = { [1] = 1, [3] = 3 }
            elseif kind == "nan" then
                cata.store.bad = 0 / 0
            elseif kind == "deep" then
                local t = {}
                local cur = t
                for i = 1, 20 do
                    cur.next = {}
                    cur = cur.next
                end
                cata.store.bad = t
            end
        end)
        cata.register_query("test.store_good_is", function(ctx, args)
            return cata.store.good == args.value and cata.store.bad == nil
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    REQUIRE( cata_lua::run_handler( "test.store_good", d, {}, &err ) );
    const std::string good = saved_state_json();

    const std::vector<std::pair<std::string, std::string>> cases = {
        { "function", "cata.store.bad.inner is a function" },
        { "cycle", "cata.store.bad.self contains itself" },
        { "mixed", "cata.store.bad mixes key types" },
        { "gap", "cata.store.bad is a list with gaps" },
        { "nan", "cata.store.bad is not a finite number" },
        { "deep", "nests tables more than 16 deep" },
    };
    for( const std::pair<std::string, std::string> &c : cases ) {
        CAPTURE( c.first );
        REQUIRE( cata_lua::run_handler( "test.store_bad", d, {
            { "kind", diag_value{ c.first } }
        }, &err ) );
        std::string written;
        const std::string msg = capture_debugmsg_during( [&written]() {
            written = saved_state_json();
        } );
        CHECK( msg.find( "test_lua_store_bad" ) != std::string::npos );
        CHECK( msg.find( c.second ) != std::string::npos );
        CHECK( msg.find( "last saved state is written instead" ) != std::string::npos );
        // The last good state is written in its place, and loads back.
        CHECK( written == good );
    }
    load_saved_state_json( good );
    const cata_lua::arg_map expect_seven = { { "value", diag_value{ 7.0 } } };
    CHECK( cata_lua::eval_condition( "test.store_good_is", d, expect_seven, &err ) );
}

TEST_CASE( "cata_lua_unreadable_store_is_kept_unchanged", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        load_saved_state_json( "{}" );
    } );

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_store_odd", "store_odd.lua", R"(
        cata.register_handler("test.store_odd_write", function(ctx)
            cata.store.fresh = 1
        end)
    )", &err ) );
    INFO( err );

    // A store saved as something other than an object or a list cannot be loaded.  It is
    // reported, and its text is written back until the mod stores something new.
    const std::string msg = capture_debugmsg_during( []() {
        load_saved_state_json( R"({ "lua_state": { "test_lua_store_odd": "just text" } })" );
    } );
    CHECK( msg.find( "test_lua_store_odd" ) != std::string::npos );
    CHECK( msg.find( "kept unchanged" ) != std::string::npos );
    CHECK( saved_state_json().find( "\"just text\"" ) != std::string::npos );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    REQUIRE( cata_lua::run_handler( "test.store_odd_write", d, {}, &err ) );
    const std::string written = saved_state_json();
    CHECK( written.find( "just text" ) == std::string::npos );
    CHECK( written.find( "\"fresh\":1" ) != std::string::npos );
}

TEST_CASE( "cata_lua_talker_id_pos_and_position_values", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_positions", "positions.lua", R"(
        cata.register_handler("test.positions", function(ctx, args)
            local u = ctx:u()
            local here = u:pos()
            u:set_var("lua_pos", here)
            local back = u:get_var("lua_pos")
            local moved = { x = here.x + 1, y = here.y, z = here.z }
            u:set_var("lua_pos_east", moved)
            local refused_partial = not pcall(function() u:set_var("bad", { x = 1, y = 2 }) end)
            local refused_fraction = not pcall(function() u:set_var("bad", { x = 1, y = 2, z = 0.5 }) end)
            local beta_id = nil
            if ctx:has_beta() then
                beta_id = ctx:npc():id()
            end
            return {
                u_id = u:id(),
                beta_id = beta_id or -1,
                beta_is_character = beta_id and 1 or 0,
                same_back = (back.x == here.x and back.y == here.y and back.z == here.z) and 1 or 0,
                ints = (math.type(here.x) == "integer" and math.type(back.z) == "integer") and 1 or 0,
                refused_partial = refused_partial and 1 or 0,
                refused_fraction = refused_fraction and 1 or 0,
                target = moved,
            }
        end)
    )", &err ) );
    INFO( err );

    clear_map();
    clear_avatar();
    on_out_of_scope cleanup( []() {
        clear_avatar();
        clear_npcs();
        clear_map();
    } );
    avatar &you = get_avatar();
    const tripoint_abs_ms here = you.pos_abs();

    SECTION( "characters have an id and positions round trip as location values" ) {
        npc &other = spawn_npc( you.pos_bub().xy() + point::south * 3, "test_talker" );
        dialogue d( get_talker_for( you ), get_talker_for( other ) );
        REQUIRE( cata_lua::run_handler( "test.positions", d, {}, &err ) );
        CHECK( d.get_value( "u_id" ).dbl() == you.getID().get_value() );
        CHECK( d.get_value( "beta_is_character" ) == 1 );
        CHECK( d.get_value( "beta_id" ).dbl() == other.getID().get_value() );
        CHECK( d.get_value( "same_back" ) == 1 );
        CHECK( d.get_value( "ints" ) == 1 );
        CHECK( d.get_value( "refused_partial" ) == 1 );
        CHECK( d.get_value( "refused_fraction" ) == 1 );

        // The values are EoC location variables, not tables or strings.
        REQUIRE( you.get_value( "lua_pos" ).is_tripoint() );
        CHECK( you.get_value( "lua_pos" ).tripoint() == here );
        REQUIRE( you.get_value( "lua_pos_east" ).is_tripoint() );
        CHECK( you.get_value( "lua_pos_east" ).tripoint() == here + tripoint::east );
        REQUIRE( d.get_value( "target" ).is_tripoint() );
        CHECK( d.get_value( "target" ).tripoint() == here + tripoint::east );
        // EoC location maths reads them.
        CHECK( eval_math_u( "distance('u', u_lua_pos_east)", d ) == Approx( 1.0 ) );
    }

    SECTION( "a monster has no id" ) {
        monster &mon = spawn_test_monster( "mon_zombie", you.pos_bub() + tripoint::east * 3 );
        dialogue d( get_talker_for( you ), get_talker_for( mon ) );
        REQUIRE( cata_lua::run_handler( "test.positions", d, {}, &err ) );
        CHECK( d.get_value( "beta_is_character" ) == 0 );
    }
}

TEST_CASE( "cata_lua_gettext_functions", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_gettext", "gettext.lua", R"(
        cata.register_handler("test.gettext", function(ctx, args)
            return {
                plain = _("You feel the weave answer."),
                empty = _(""),
                one = n_gettext("%d combo", "%d combos", 1),
                many = n_gettext("%d combo", "%d combos", 3),
                negative = n_gettext("%d combo", "%d combos", -1),
                formatted = string.format(n_gettext("%d combo", "%d combos", 2), 2),
                bad_arg = pcall(function() return _(nil) end) and 0 or 1,
            }
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    REQUIRE( cata_lua::run_handler( "test.gettext", d, {}, &err ) );
    // Tests run untranslated, so the lookups give the source text back.
    CHECK( d.get_value( "plain" ).str() == "You feel the weave answer." );
    CHECK( d.get_value( "empty" ).str().empty() );
    CHECK( d.get_value( "one" ).str() == "%d combo" );
    CHECK( d.get_value( "many" ).str() == "%d combos" );
    CHECK( d.get_value( "negative" ).str() == "%d combo" );
    CHECK( d.get_value( "formatted" ).str() == "2 combos" );
    CHECK( d.get_value( "bad_arg" ) == 1 );
}

TEST_CASE( "cata_lua_argument_edge_cases", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        clear_avatar();
    } );

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_edges", "edges.lua", R"(
        local function refused(fn)
            return pcall(fn) and 0 or 1
        end
        local function nest(levels)
            local t = { 1 }
            for _ = 1, levels do
                t = { t }
            end
            return t
        end
        cata.register_handler("test.edges", function(ctx, args)
            return {
                empty_one = n_gettext("", "many", 1),
                empty_many = n_gettext("", "many", 3),
                min_int = n_gettext("one", "many", -2147483648),
                string_coords = refused(function()
                    ctx:set_context("p", { x = "1", y = "2", z = "3" })
                end),
                bad_bodypart = refused(function()
                    return ctx:u():has_effect("downed", "no_such_part")
                end),
                bad_bodypart_intensity = refused(function()
                    return ctx:u():effect_intensity("downed", "no_such_part")
                end),
                good_bodypart = refused(function()
                    return ctx:u():has_effect("downed", "torso")
                end),
                nan_delay = refused(function()
                    ctx:queue_eoc("EOC_LUA_TEST_OUT_CTX", 0 / 0)
                end),
                deep_ok = refused(function() ctx:set_context("deep", nest(15)) end),
                too_deep = refused(function() ctx:set_context("deep", nest(17)) end),
            }
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    dialogue d( get_talker_for( get_avatar() ), nullptr );
    REQUIRE( cata_lua::run_handler( "test.edges", d, {}, &err ) );
    // gettext maps "" to the catalogue header, so it is never looked up.
    CHECK( d.get_value( "empty_one" ).str().empty() );
    CHECK( d.get_value( "empty_many" ).str() == "many" );
    CHECK( d.get_value( "min_int" ).str() == "many" );
    CHECK( d.get_value( "string_coords" ) == 1 );
    CHECK( d.get_value( "bad_bodypart" ) == 1 );
    CHECK( d.get_value( "bad_bodypart_intensity" ) == 1 );
    CHECK( d.get_value( "good_bodypart" ) == 0 );
    CHECK( d.get_value( "nan_delay" ) == 1 );
    CHECK( d.get_value( "deep_ok" ) == 0 );
    CHECK( d.get_value( "too_deep" ) == 1 );
}

TEST_CASE( "cata_lua_menu_binding", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }
    on_out_of_scope cleanup( []() {
        cata_lua::clear_menu_answers_for_test();
        cata_lua::remove_event_handlers_for_test( "test_lua_menu" );
        get_globals().remove_global_value( "lua_menu_in_event" );
        get_globals().remove_global_value( "lua_menu_via_eoc" );
        clear_map();
        clear_avatar();
        clear_npcs();
    } );
    const bool wakes_handled_by_mods = cata_lua::has_event_handler( event_type::character_wakes_up );

    std::string err;
    REQUIRE( cata_lua::load_mod_chunks_for_test( { {
            "test_lua_menu", R"(
                local function gateways()
                    return {
                        title = _("Choose a gateway."),
                        entries = {
                            { text = "Home", desc = "The cabin.", key = "h" },
                            { text = "Lab", disabled = "Too far away." },
                            { text = "Shelter" },
                        },
                    }
                end
                cata.register_handler("test.menu", function(ctx, args)
                    local spec = gateways()
                    if args.no_cancel == 1 then
                        spec.allow_cancel = false
                    end
                    if args.no_title == 1 then
                        spec.title = nil
                    end
                    spec.selected = args.selected
                    return { choice = ctx:menu(spec) or 0 }
                end)
                -- About 100,000 instructions before each menu.
                cata.register_handler("test.menu_loop", function(ctx, args)
                    local shown = 0
                    for _ = 1, args.times do
                        for _ = 1, 50000 do
                            shown = shown + 0
                        end
                        ctx:menu(gateways())
                        shown = shown + 1
                    end
                    return { shown = shown }
                end)
                cata.register_handler("test.menu_disabled_false", function(ctx)
                    local far = false
                    return { choice = ctx:menu({ entries = {
                        { text = "Near", disabled = far and "Too far away." },
                    } }) or 0 }
                end)
                cata.register_handler("test.menu_via_eoc", function(ctx)
                    local ok, msg = pcall(function() return ctx:menu(gateways()) end)
                    ctx:set_global("lua_menu_via_eoc", ok and "opened" or msg)
                end)
                cata.register_handler("test.menu_errors", function(ctx, args)
                    local function refused(spec)
                        return pcall(function() return ctx:menu(spec) end) and 0 or 1
                    end
                    local many = {}
                    for i = 1, 201 do
                        many[i] = { text = "x" }
                    end
                    return {
                        too_many = refused({ entries = many }),
                        bad_cancel = refused({ allow_cancel = 0, entries = { { text = "a" } } }),
                        dup_key = refused({ entries = { { text = "a", key = "a" },
                                                        { text = "b", key = "a" } } }),
                        non_ascii_key = refused({ entries = { { text = "a", key = "\xE9" } } }),
                        stuck = refused({ allow_cancel = false,
                                          entries = { { text = "a", disabled = "no" } } }),
                        not_table = refused("menu"),
                        no_entries = refused({ entries = {} }),
                        missing_text = refused({ entries = { { desc = "x" } } }),
                        bad_key = refused({ entries = { { text = "a", key = "ab" } } }),
                        bad_key_symbol = refused({ entries = { { text = "a", key = "!" } } }),
                        bad_desc = refused({ entries = { { text = "a", desc = 3 } } }),
                        bad_selected = refused({ selected = "a", entries = { { text = "a" } } }),
                        selected_zero = refused({ selected = 0, entries = { { text = "a" } } }),
                    }
                end)
                cata.register_query("test.menu_in_query", function(ctx)
                    return ctx:menu(gateways()) ~= nil
                end)
                cata.on_event("character_wakes_up", function(ctx, ev)
                    local ok, msg = pcall(function() return ctx:menu(gateways()) end)
                    ctx:set_global("lua_menu_in_event", ok and "opened" or msg)
                    ctx:run_eoc("EOC_LUA_TEST_MENU_VIA_EOC")
                end)
            )"
        }
    }, &err ) );
    INFO( err );

    clear_map();
    clear_avatar();
    avatar &you = get_avatar();
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "the player's choice comes back as its index" ) {
        cata_lua::set_menu_answers_for_test( { 3 } );
        REQUIRE( cata_lua::run_handler( "test.menu", d, {}, &err ) );
        CHECK( d.get_value( "choice" ) == 3 );
        const cata_lua::menu_for_test shown = cata_lua::last_menu_for_test();
        CHECK( shown.title == "Choose a gateway." );
        CHECK( shown.allow_cancel );
        REQUIRE( shown.entries.size() == 3 );
        CHECK( shown.entries[0].text == "Home" );
        CHECK( shown.entries[0].desc == "The cabin." );
        CHECK( shown.entries[0].key == 'h' );
        CHECK( shown.entries[1].disabled == "Too far away." );
        CHECK( shown.entries[2].key == -1 );
    }

    SECTION( "cancelling, a disabled entry or no answer left" ) {
        cata_lua::set_menu_answers_for_test( { 0, 2, 4 } );
        for( int i = 0; i < 3; ++i ) {
            CAPTURE( i );
            REQUIRE( cata_lua::run_handler( "test.menu", d, {}, &err ) );
            CHECK( d.get_value( "choice" ) == 0 );
        }
        // A fresh queue clears the last menu, so this proves the refused menu is recorded.
        cata_lua::set_menu_answers_for_test( {} );
        CHECK_FALSE( cata_lua::run_handler( "test.menu", d, {}, &err ) );
        CHECK( err.find( "no test answer queued" ) != std::string::npos );
        const cata_lua::menu_for_test shown = cata_lua::last_menu_for_test();
        CHECK( shown.entries.size() == 3 );
        cata_lua::set_menu_answers_for_test( { 1 } );
        REQUIRE( cata_lua::run_handler( "test.menu", d, { { "no_cancel", diag_value{ 1.0 } } }, &err ) );
        CHECK( d.get_value( "choice" ) == 1 );
        CHECK_FALSE( cata_lua::last_menu_for_test().allow_cancel );
        // A menu that cannot be cancelled cannot take a cancel or a disabled entry either.
        for( int answer : {
                 0, 2
             } ) {
            CAPTURE( answer );
            cata_lua::set_menu_answers_for_test( { answer } );
            CHECK_FALSE( cata_lua::run_handler( "test.menu", d, { { "no_cancel", diag_value{ 1.0 } } },
            &err ) );
            CHECK( err.find( "cannot be cancelled" ) != std::string::npos );
        }
    }

    SECTION( "defaults and a false disabled reason" ) {
        cata_lua::set_menu_answers_for_test( { 2, 1 } );
        REQUIRE( cata_lua::run_handler( "test.menu", d, { { "no_title", diag_value{ 1.0 } } }, &err ) );
        CHECK( cata_lua::last_menu_for_test().title == "Select an option." );
        REQUIRE( cata_lua::run_handler( "test.menu_disabled_false", d, {}, &err ) );
        CHECK( d.get_value( "choice" ) == 1 );
        REQUIRE( cata_lua::last_menu_for_test().entries.size() == 1 );
        CHECK( cata_lua::last_menu_for_test().entries[0].disabled.empty() );
    }

    SECTION( "the menu can open on a given entry" ) {
        cata_lua::set_menu_answers_for_test( { 1, 1, 1 } );
        REQUIRE( cata_lua::run_handler( "test.menu", d, {}, &err ) );
        CHECK( cata_lua::last_menu_for_test().selected == 0 );
        REQUIRE( cata_lua::run_handler( "test.menu", d, { { "selected", diag_value{ 3.0 } } }, &err ) );
        CHECK( cata_lua::last_menu_for_test().selected == 3 );
        // Past the end of a list that has got shorter.
        REQUIRE( cata_lua::run_handler( "test.menu", d, { { "selected", diag_value{ 9.0 } } }, &err ) );
        CHECK( cata_lua::last_menu_for_test().selected == 3 );
    }

    SECTION( "each choice restarts the instruction budget, but cancelling does not" ) {
        const diag_value times{ 20.0 };
        cata_lua::set_menu_answers_for_test( std::vector<int>( 20, 1 ) );
        REQUIRE( cata_lua::run_handler( "test.menu_loop", d, { { "times", times } }, &err ) );
        CHECK( d.get_value( "shown" ) == 20 );
        cata_lua::set_menu_answers_for_test( std::vector<int>( 20, 0 ) );
        CHECK_FALSE( cata_lua::run_handler( "test.menu_loop", d, { { "times", times } }, &err ) );
        CHECK( err.find( "instruction limit" ) != std::string::npos );
    }

    SECTION( "an NPC alpha gets no menu" ) {
        npc &other = spawn_npc( you.pos_bub().xy() + point::south * 3, "test_talker" );
        cata_lua::set_menu_answers_for_test( { 1 } );
        dialogue npc_d( get_talker_for( other ), get_talker_for( you ) );
        REQUIRE( cata_lua::run_handler( "test.menu", npc_d, {}, &err ) );
        CHECK( npc_d.get_value( "choice" ) == 0 );
        // The queued answer is still there for the player's menu.
        REQUIRE( cata_lua::run_handler( "test.menu", d, {}, &err ) );
        CHECK( d.get_value( "choice" ) == 1 );
    }

    SECTION( "a monster alpha or no alpha gets no menu" ) {
        monster &mon = spawn_test_monster( "mon_zombie", you.pos_bub() + tripoint::east * 3 );
        cata_lua::set_menu_answers_for_test( { 1 } );
        dialogue mon_d( get_talker_for( mon ), nullptr );
        REQUIRE( cata_lua::run_handler( "test.menu", mon_d, {}, &err ) );
        CHECK( mon_d.get_value( "choice" ) == 0 );
        dialogue empty_d( nullptr, nullptr );
        REQUIRE( cata_lua::run_handler( "test.menu", empty_d, {}, &err ) );
        CHECK( empty_d.get_value( "choice" ) == 0 );
        REQUIRE( cata_lua::run_handler( "test.menu", d, {}, &err ) );
        CHECK( d.get_value( "choice" ) == 1 );
    }

    SECTION( "malformed menus are refused" ) {
        cata_lua::set_menu_answers_for_test( {} );
        REQUIRE( cata_lua::run_handler( "test.menu_errors", d, {}, &err ) );
        for( const char *key : {
                 "too_many", "bad_cancel", "dup_key", "non_ascii_key", "stuck", "not_table",
                 "no_entries", "missing_text", "bad_key", "bad_key_symbol", "bad_desc",
                 "bad_selected", "selected_zero"
             } ) {
            CAPTURE( key );
            CHECK( d.get_value( key ) == 1 );
        }
    }

    SECTION( "queries and event handlers cannot open menus" ) {
        cata_lua::set_menu_answers_for_test( { 1, 1 } );
        CHECK_FALSE( cata_lua::eval_condition( "test.menu_in_query", d, {}, &err ) );
        CHECK( !err.empty() );
        get_event_bus().send<event_type::character_wakes_up>( you.getID() );
        const diag_value *in_event = get_globals().maybe_get_global_value( "lua_menu_in_event" );
        REQUIRE( in_event != nullptr );
        CHECK( in_event->str().find( "cannot open a menu inside a cata.on_event() handler" ) !=
               std::string::npos );
        // The refusal holds through an EoC that the handler runs.
        const diag_value *via_eoc = get_globals().maybe_get_global_value( "lua_menu_via_eoc" );
        REQUIRE( via_eoc != nullptr );
        CHECK( via_eoc->str().find( "cannot open a menu inside a cata.on_event() handler" ) !=
               std::string::npos );
        // Neither consumed an answer.
        REQUIRE( cata_lua::run_handler( "test.menu", d, {}, &err ) );
        CHECK( d.get_value( "choice" ) == 1 );
    }

    cata_lua::remove_event_handlers_for_test( "test_lua_menu" );
    CHECK( cata_lua::has_event_handler( event_type::character_wakes_up ) == wakes_handled_by_mods );
}

TEST_CASE( "cata_lua_requirement_queries", "[lua]" )
{
    if( !cata_lua::is_enabled() ) {
        return;
    }

    std::string err;
    REQUIRE( cata_lua::load_chunk_for_test( "test_lua_requirements", "requirements.lua", R"(
        cata.register_handler("test.requirements", function(ctx)
            local u = ctx:u()
            return {
                strength = u:stat("strength"),
                dexterity = u:stat("dexterity"),
                intelligence = u:stat("intelligence"),
                perception = u:stat("perception"),
                highest = u:highest_spell_level(),
                class_sum = u:spell_level_sum("test_trait"),
                knapping = u:has_proficiency("prof_knapping") and 1 or 0,
                metalworking = u:has_proficiency("prof_metalworking") and 1 or 0,
                cudgel = u:knows_recipe("cudgel") and 1 or 0,
            }
        end)
        cata.register_handler("test.requirement_errors", function(ctx)
            local u = ctx:u()
            local function refused(fn, ...)
                return pcall(fn, ...) and 0 or 1
            end
            return {
                bad_stat = refused(u.stat, u, "charisma"),
                bad_class = refused(u.spell_level_sum, u, "no_such_trait"),
                bad_proficiency = refused(u.has_proficiency, u, "no_such_proficiency"),
                bad_recipe = refused(u.knows_recipe, u, "no_such_recipe"),
                bad_kind = refused(cata.name_of, "monster", "mon_zombie"),
                bad_name = refused(cata.name_of, "trait", "no_such_trait"),
                bad_description = refused(cata.description_of, "skill", "no_such_skill"),
            }
        end)
        cata.register_handler("test.names", function(ctx, args)
            return {
                name = cata.name_of(args.kind, args.id),
                description = cata.description_of(args.kind, args.id),
            }
        end)
        cata.register_handler("test.mods", function(ctx)
            return {
                present = cata.mod_is_loaded("test_data") and 1 or 0,
                absent = cata.mod_is_loaded("no_such_mod") and 1 or 0,
            }
        end)
    )", &err ) );
    INFO( err );

    clear_avatar();
    on_out_of_scope cleanup( []() {
        clear_avatar();
    } );
    avatar &you = get_avatar();
    dialogue d( get_talker_for( you ), nullptr );

    SECTION( "what a new character knows" ) {
        REQUIRE( cata_lua::run_handler( "test.requirements", d, {}, &err ) );
        CHECK( d.get_value( "highest" ) == -1 );
        CHECK( d.get_value( "class_sum" ) == 0 );
        CHECK( d.get_value( "knapping" ) == 0 );
        CHECK( d.get_value( "metalworking" ) == 0 );
        CHECK( d.get_value( "cudgel" ) == 0 );
    }

    SECTION( "stats, spells, proficiencies and recipes" ) {
        you.str_max = 13;
        you.dex_max = 11;
        you.int_max = 9;
        you.per_max = 7;
        you.reset();
        you.magic->learn_spell( spell_test_eoc_spell, you, true );
        you.magic->learn_spell( spell_test_spell_json, you, true );
        you.magic->learn_spell( spell_test_spell_pew, you, true );
        you.magic->set_spell_level( spell_test_eoc_spell, 5, &you );
        you.magic->set_spell_level( spell_test_spell_json, 1, &you );
        you.magic->set_spell_level( spell_test_spell_pew, 7, &you );
        you.add_proficiency( prof_knapping, true );
        you.learn_recipe( &recipe_cudgel.obj() );
        // A bionic, mutation or drug counts, as it does for the character's own rolls.
        you.str_cur -= 2;

        REQUIRE( cata_lua::run_handler( "test.requirements", d, {}, &err ) );
        CHECK( d.get_value( "strength" ) == 11 );
        CHECK( d.get_value( "dexterity" ) == 11 );
        CHECK( d.get_value( "intelligence" ) == 9 );
        CHECK( d.get_value( "perception" ) == 7 );
        CHECK( d.get_value( "highest" ) == 7 );
        // The third spell is of another class.
        CHECK( d.get_value( "class_sum" ) == 6 );
        CHECK( d.get_value( "knapping" ) == 1 );
        CHECK( d.get_value( "metalworking" ) == 0 );
        CHECK( d.get_value( "cudgel" ) == 1 );
    }

    SECTION( "names and descriptions" ) {
        const std::vector<std::tuple<std::string, std::string, std::string, std::string>> expected = {
            { "trait", trait_SPIRITUAL.str(), trait_SPIRITUAL->name(), trait_SPIRITUAL->desc() },
            { "skill", skill_swimming.str(), skill_swimming->name(), skill_swimming->description() },
            {
                "spell", spell_test_spell_pew.str(), spell_test_spell_pew->name.translated(),
                spell_test_spell_pew->description.translated()
            },
            {
                "proficiency", prof_knapping.str(), prof_knapping->name(),
                prof_knapping->description()
            },
            {
                "recipe", recipe_cudgel.str(), recipe_cudgel->result_name(),
                recipe_cudgel->description.translated()
            }
        };
        for( const std::tuple<std::string, std::string, std::string, std::string> &object : expected ) {
            CAPTURE( std::get<0>( object ) );
            REQUIRE( cata_lua::run_handler( "test.names", d, {
                { "kind", diag_value{ std::get<0>( object ) } },
                { "id", diag_value{ std::get<1>( object ) } }
            }, &err ) );
            CHECK( !std::get<2>( object ).empty() );
            CHECK( d.get_value( "name" ) == std::get<2>( object ) );
            CHECK( d.get_value( "description" ) == std::get<3>( object ) );
        }
    }

    SECTION( "loaded mods" ) {
        REQUIRE( cata_lua::run_handler( "test.mods", d, {}, &err ) );
        CHECK( d.get_value( "present" ) == 1 );
        CHECK( d.get_value( "absent" ) == 0 );
    }

    SECTION( "unknown ids raise errors" ) {
        REQUIRE( cata_lua::run_handler( "test.requirement_errors", d, {}, &err ) );
        for( const char *key : {
                 "bad_stat", "bad_class", "bad_proficiency", "bad_recipe", "bad_kind", "bad_name",
                 "bad_description"
             } ) {
            CAPTURE( key );
            CHECK( d.get_value( key ) == 1 );
        }
    }
}
