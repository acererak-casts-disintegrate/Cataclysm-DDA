#include <cstddef>
#include <string>
#include <vector>

#include "avatar.h"
#include "bionics.h"
#include "cata_catch.h"
#include "cata_lua.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "condition.h"
#include "debug.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "flexbuffer_json.h"
#include "global_vars.h"
#include "json_loader.h"
#include "math_parser.h"
#include "math_parser_diag_value.h"
#include "player_helpers.h"
#include "talker.h"
#include "type_id.h"
#include "units.h"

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
