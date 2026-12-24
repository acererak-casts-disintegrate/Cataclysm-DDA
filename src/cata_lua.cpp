#include "cata_lua.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_path.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character.h"
#include "condition.h"
#include "coordinates.h"
#include "creature.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "enum_conversions.h"
#include "event.h"
#include "filesystem.h"
#include "field.h"
#include "field_type.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "global_vars.h"
#include "json.h"
#include "line.h"
#include "map.h"
#include "magic.h"
#include "mapdata.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "output.h"
#include "proficiency.h"
#include "recipe.h"
#include "rng.h"
#include "skill.h"
#include "talker.h"
#include "translations.h"
#include "trap.h"
#include "vpart_position.h"
#include "uilist.h"
#include "units.h"
#include "worldfactory.h"

#if defined(CATA_LUA) && CATA_LUA
#include "lua/lua.h"
#include "lua/lauxlib.h"
#include "lua/lualib.h"
#endif

namespace cata_lua
{

namespace
{

thread_local int tl_eoc_lua_depth = 0;
thread_local int tl_eoc_lua_max_depth = depth_guard::default_max_depth;

lua_call_spec::arg_eval_fn parse_lua_arg_value( const JsonValue &jv, int depth = 0 )
{
    if( depth > 16 ) {
        jv.throw_error( "Lua argument nesting limit exceeded" );
    }
    if( jv.test_bool() ) {
        const double v = jv.get_bool() ? 1.0 : 0.0;
        return [v]( const_dialogue const & ) {
            return diag_value{ v };
        };
    }
    if( jv.test_number() ) {
        const double v = jv.get_float();
        return [v]( const_dialogue const & ) {
            return diag_value{ v };
        };
    }
    if( jv.test_string() ) {
        std::string s = jv.get_string();
        return [s = std::move( s )]( const_dialogue const & ) {
            return diag_value{ s };
        };
    }
    if( jv.test_array() ) {
        std::vector<lua_call_spec::arg_eval_fn> elems;
        for( const JsonValue elem : jv.get_array() ) {
            elems.emplace_back( parse_lua_arg_value( elem, depth + 1 ) );
        }
        return [elems = std::move( elems )]( const_dialogue const & d ) {
            diag_array arr;
            arr.reserve( elems.size() );
            for( const lua_call_spec::arg_eval_fn &fn : elems ) {
                arr.emplace_back( fn( d ) );
            }
            return diag_value{ std::move( arr ) };
        };
    }
    if( jv.test_object() ) {
        JsonObject obj = jv.get_object();
        if( obj.has_array( "math" ) ) {
            // get_dbl_or_var() reads, and checks, its own view of the object.
            obj.allow_omitted_members();
            dbl_or_var expr = get_dbl_or_var( jv );
            return [expr = std::move( expr )]( const_dialogue const & d ) {
                return diag_value{ expr.evaluate( d ) };
            };
        }
        var_info info = read_var_info( obj );
        return [info = std::move( info )]( const_dialogue const & d ) {
            const diag_value *val = maybe_read_var_value( info, d );
            return val != nullptr ? *val : diag_value{};
        };
    }
    jv.throw_error( "Unsupported JSON value type in Lua args" );
}

void parse_lua_arg_object( const JsonObject &args_obj,
                           std::vector<std::pair<std::string, lua_call_spec::arg_eval_fn>> &out )
{
    for( const JsonMember jm : args_obj ) {
        out.emplace_back( jm.name(), parse_lua_arg_value( jm ) );
    }
}

std::set<std::pair<std::string, ref_kind>> &json_references()
{
    static std::set<std::pair<std::string, ref_kind>> refs;
    return refs;
}

} // namespace

void note_json_reference( const std::string &name, ref_kind kind )
{
    json_references().emplace( name, kind );
}

void lua_call_spec::load( const JsonObject &jo, std::string_view member, ref_kind kind )
{
    args.clear();
    const std::string key( member );
    bool late_bound = false;
    if( jo.has_string( key ) ) {
        handler = jo.get_string( key );
        if( jo.has_object( "args" ) ) {
            parse_lua_arg_object( jo.get_object( "args" ), args );
        }
        late_bound = jo.get_bool( "late_bound", false );
    } else if( jo.has_object( key ) ) {
        JsonObject sub = jo.get_object( key );
        handler = sub.get_string( "handler" );
        if( sub.has_object( "args" ) ) {
            parse_lua_arg_object( sub.get_object( "args" ), args );
        }
        late_bound = sub.get_bool( "late_bound", false );
    } else {
        jo.throw_error_at( key, "Expected handler name string or object with 'handler'" );
    }
    if( handler.empty() ) {
        jo.throw_error_at( key, "Lua handler name cannot be empty" );
    }
    if( !late_bound ) {
        note_json_reference( handler, kind );
    }
}

arg_map lua_call_spec::evaluate_args( const_dialogue const &d ) const
{
    arg_map out;
    out.reserve( args.size() );
    for( const auto &kv : args ) {
        out.emplace( kv.first, kv.second( d ) );
    }
    return out;
}

namespace
{

// Saved-state JSON text per mod ident, as last loaded from or written to a save.  Kept for
// mods that are not loaded (and in CATA_LUA=0 builds) so their state is written back as is,
// and used as the fallback when a loaded mod's store cannot be saved.
std::map<std::string, std::string> &saved_state_texts()
{
    static std::map<std::string, std::string> texts;
    return texts;
}

// Mods whose saved state failed to load: their text is kept, and written back unchanged
// until the mod stores something new.
std::set<std::string> &unreadable_states()
{
    static std::set<std::string> mods;
    return mods;
}

void clear_saved_state()
{
    saved_state_texts().clear();
    unreadable_states().clear();
}

constexpr int max_saved_state_depth = 16;

// Opens a JsonOut on os that writes floating-point numbers with full precision.
void set_full_precision( std::ostringstream &os )
{
    os.unsetf( std::ios_base::floatfield );
    os.precision( std::numeric_limits<double>::max_digits10 );
}

// True for a number that a save stores as a Lua integer: one with no fractional part.
bool json_number_is_integral( const JsonValue &jv )
{
    const double d = jv.get_float();
    return std::isfinite( d ) && std::floor( d ) == d &&
           std::fabs( d ) < 9.2e18;
}

void copy_json_value( const JsonValue &jv, JsonOut &out, int depth )
{
    if( depth > max_saved_state_depth ) {
        jv.throw_error( "Lua saved state nests too deeply" );
    }
    if( jv.test_object() ) {
        JsonObject obj = jv.get_object();
        obj.allow_omitted_members();
        out.start_object();
        for( const JsonMember jm : obj ) {
            out.member( jm.name() );
            copy_json_value( jm, out, depth + 1 );
        }
        out.end_object();
    } else if( jv.test_array() ) {
        out.start_array();
        for( const JsonValue elem : jv.get_array() ) {
            copy_json_value( elem, out, depth + 1 );
        }
        out.end_array();
    } else if( jv.test_string() ) {
        out.write( jv.get_string() );
    } else if( jv.test_bool() ) {
        out.write( jv.get_bool() );
    } else if( jv.test_number() ) {
        if( json_number_is_integral( jv ) ) {
            out.write( jv.get_int64() );
        } else {
            out.write( jv.get_float() );
        }
    } else {
        jv.throw_error( "Lua saved state holds an unsupported JSON value" );
    }
}

std::string json_value_text( const JsonValue &jv )
{
    std::ostringstream os;
    JsonOut out( os );
    set_full_precision( os );
    copy_json_value( jv, out, 0 );
    return os.str();
}

// Writes `"lua_state": { mod: <state>, ... }` from saved_state_texts(), or nothing when
// there is no state.
void write_saved_state_member( JsonOut &jsout )
{
    if( saved_state_texts().empty() ) {
        return;
    }
    jsout.member( "lua_state" );
    jsout.start_object();
    for( const std::pair<const std::string, std::string> &entry : saved_state_texts() ) {
        jsout.member( entry.first );
        // The text is JSON this file wrote itself; insert it as is.
        *jsout.get_stream() << entry.second;
        jsout.set_need_separator();
    }
    jsout.end_object();
}

} // namespace

depth_guard::depth_guard( const char *context_label )
{
    if( tl_eoc_lua_depth >= tl_eoc_lua_max_depth ) {
        debugmsg( "EoC/Lua maximum recursion depth (%d) exceeded in %s; aborting.",
                  tl_eoc_lua_max_depth, context_label ? context_label : "unknown" );
        entered_ = false;
        return;
    }
    ++tl_eoc_lua_depth;
    entered_ = true;
}

depth_guard::~depth_guard()
{
    if( entered_ ) {
        --tl_eoc_lua_depth;
    }
}

int depth_guard::current_depth()
{
    return tl_eoc_lua_depth;
}

int depth_guard::max_depth()
{
    return tl_eoc_lua_max_depth;
}

void depth_guard::set_max_depth( int limit )
{
    tl_eoc_lua_max_depth = std::max( 1, limit );
}

#if defined(CATA_LUA) && CATA_LUA

namespace
{

constexpr std::size_t default_memory_limit = 32U * 1024U * 1024U;
constexpr int default_instruction_limit = 500000;
constexpr int max_table_depth = 16;
// Map tiles that the map and creature queries may visit in one call into Lua, so a script
// cannot spend unbounded C++ time that the instruction limit does not count.
constexpr int default_map_query_budget = 250000;
// Largest radius or range the queries take: the player's view distance.
constexpr int max_query_radius = 60;

const char *const reg_key_runtime = "cata_lua.runtime";
const char *const reg_key_handlers = "cata_lua.handlers";
const char *const reg_key_queries = "cata_lua.queries";
const char *const reg_key_services = "cata_lua.services";
const char *const reg_key_mod_envs = "cata_lua.mod_envs";
const char *const reg_key_mod_loaded = "cata_lua.mod_loaded";
const char *const reg_key_shared_globals = "cata_lua.shared_globals";
// name -> registering mod ident, one table per registry, for duplicate detection.
const char *const reg_key_handler_owners = "cata_lua.handler_owners";
const char *const reg_key_query_owners = "cata_lua.query_owners";
const char *const reg_key_service_owners = "cata_lua.service_owners";
// mod ident -> that mod's cata.store table.
const char *const reg_key_stores = "cata_lua.stores";
// Array of { mod = ident, fn = callback } queued by cata.on_loaded() during script load.
const char *const reg_key_on_loaded = "cata_lua.on_loaded";
// event name -> array of { mod = ident, fn = handler } registered by cata.on_event(); a
// handler that raises an error gets `disabled = true`.
const char *const reg_key_event_handlers = "cata_lua.event_handlers";

// Standard library tables that every mod receives its own shallow copy of.
constexpr std::array<const char *, 4> per_mod_library_tables = {
    LUA_STRLIBNAME, LUA_TABLIBNAME, LUA_MATHLIBNAME, LUA_UTF8LIBNAME
};

const char *const mt_context = "cata.context";
const char *const mt_talker = "cata.talker";

const field_type_str_id field_fd_clairvoyant( "fd_clairvoyant" );

struct lua_memory_tracker {
    std::size_t used = 0;
    std::size_t limit = default_memory_limit;
};

struct lua_ctx_ud {
    std::uint64_t scope_id = 0;
    dialogue *mut_d = nullptr;
    const_dialogue const *const_d = nullptr;
    bool is_query = true;
};

struct lua_talker_ud {
    std::uint64_t scope_id = 0;
    talker *mut_t = nullptr;
    const_talker const *const_t = nullptr;
    bool is_query = true;
    // Nonzero for a talker from ctx:creatures(): it is valid only while the runtime's
    // creature_generation still has this value.
    std::uint64_t generation = 0;
};

// A talker that ctx:creatures() made, owned until the call scope it belongs to ends.
struct scoped_talker {
    std::uint64_t scope_id = 0;
    std::unique_ptr<const_talker> owner;
};

struct lua_runtime {
    lua_State *L = nullptr;
    lua_memory_tracker mem;
    int inst_limit = default_instruction_limit;
    int inst_remaining = 0;
    int hook_step = 1000;
    int call_nesting = 0;
    // True while mod scripts load; cata.on_loaded() is only accepted then.
    bool loading_scripts = false;
    // Nesting depth of cata.on_event() dispatch.  ctx:menu() refuses to open a menu while
    // it is above zero, so a menu never appears in the middle of a turn.
    int event_dispatch_depth = 0;
    std::uint64_t next_scope_id = 1;
    std::vector<std::uint64_t> active_scopes;
    // Tiles the map and creature queries may still visit in the current call into Lua.
    int map_budget_limit = default_map_query_budget;
    int map_budget_remaining = 0;
    // Raised before ctx:run_eoc(), which can kill or move creatures, so creature talkers
    // from ctx:creatures() made before it can no longer be used.
    std::uint64_t creature_generation = 1;
    std::vector<scoped_talker> scoped_talkers;
    std::unordered_map<std::string, std::filesystem::path> mod_lua_roots;
    // Indexed by event_type: true while that type has an enabled cata.on_event() handler.
    // Lets the event forwarder skip every other event without touching Lua.
    std::vector<bool> event_has_handlers;

    ~lua_runtime() {
        close();
    }

    void close() {
        if( L != nullptr ) {
            lua_close( L );
            L = nullptr;
        }
        mem.used = 0;
        inst_remaining = 0;
        call_nesting = 0;
        active_scopes.clear();
        scoped_talkers.clear();
        map_budget_remaining = 0;
        mod_lua_roots.clear();
        event_has_handlers.clear();
        loading_scripts = false;
        event_dispatch_depth = 0;
    }

    // What one call into Lua may spend.
    void refill_budgets() {
        inst_remaining = inst_limit;
        map_budget_remaining = map_budget_limit;
    }

    bool is_scope_active( std::uint64_t id ) const {
        return std::find( active_scopes.begin(), active_scopes.end(), id ) != active_scopes.end();
    }
};

lua_runtime &get_runtime()
{
    static lua_runtime rt;
    return rt;
}

void *tracked_lua_alloc( void *ud, void *ptr, std::size_t osize, std::size_t nsize )
{
    lua_memory_tracker *tracker = static_cast<lua_memory_tracker *>( ud );
    const std::size_t old_size = ptr != nullptr ? osize : 0U;

    if( nsize == 0U ) {
        if( ptr != nullptr ) {
            tracker->used = tracker->used >= old_size ? ( tracker->used - old_size ) : 0U;
            std::free( ptr );
        }
        return nullptr;
    }

    if( nsize > old_size ) {
        const std::size_t delta = nsize - old_size;
        if( tracker->used > tracker->limit || delta > ( tracker->limit - tracker->used ) ) {
            return nullptr;
        }
    }

    void *new_ptr = std::realloc( ptr, nsize );
    if( new_ptr == nullptr ) {
        return nullptr;
    }

    if( nsize >= old_size ) {
        tracker->used += ( nsize - old_size );
    } else {
        const std::size_t shrink = old_size - nsize;
        tracker->used = tracker->used >= shrink ? ( tracker->used - shrink ) : 0U;
    }
    return new_ptr;
}

int lua_panic_handler( lua_State *L )
{
    const char *msg = lua_tostring( L, -1 );
    cata_fatal( "Unprotected Lua error: %s", msg ? msg : "(no message)" );
    return 0;
}

void lua_instruction_hook( lua_State *L, lua_Debug * /*ar*/ )
{
    lua_runtime *rt = nullptr;
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_runtime );
    rt = static_cast<lua_runtime *>( lua_touserdata( L, -1 ) );
    lua_pop( L, 1 );
    if( rt == nullptr ) {
        return;
    }
    rt->inst_remaining -= rt->hook_step;
    if( rt->inst_remaining <= 0 ) {
        luaL_error( L, "Lua instruction limit (%d) exceeded", rt->inst_limit );
    }
}

struct lua_call_scope_guard {
    lua_runtime &rt;
    std::uint64_t scope_id = 0;
    bool installed_hook = false;

    explicit lua_call_scope_guard( lua_runtime &runtime_in ) : rt( runtime_in ) {
        scope_id = rt.next_scope_id++;
        rt.active_scopes.push_back( scope_id );
        if( rt.call_nesting == 0 ) {
            rt.refill_budgets();
            rt.hook_step = std::max( 1, std::min( 1000, rt.inst_limit ) );
            lua_sethook( rt.L, lua_instruction_hook, LUA_MASKCOUNT, rt.hook_step );
            installed_hook = true;
        }
        ++rt.call_nesting;
    }

    ~lua_call_scope_guard() {
        --rt.call_nesting;
        if( installed_hook && rt.L != nullptr ) {
            lua_sethook( rt.L, nullptr, 0, 0 );
        }
        auto it = std::find( rt.active_scopes.begin(), rt.active_scopes.end(), scope_id );
        if( it != rt.active_scopes.end() ) {
            rt.active_scopes.erase( it );
        }
        const std::uint64_t id = scope_id;
        rt.scoped_talkers.erase( std::remove_if( rt.scoped_talkers.begin(), rt.scoped_talkers.end(),
        [id]( const scoped_talker & st ) {
            return st.scope_id == id;
        } ), rt.scoped_talkers.end() );
    }

    lua_call_scope_guard( const lua_call_scope_guard & ) = delete;
    lua_call_scope_guard &operator=( const lua_call_scope_guard & ) = delete;
};

// Trampoline translating C++ std::exception throws into Lua errors.
// Lua is compiled as C++ (using native C++ exceptions for LUAI_THROW/LUAI_TRY),
// so non-std::exception throws (specifically Lua's internal lua_longjmp *)
// propagate cleanly through C++ stack unwinding to luaD_rawrunprotected.
template<typename Fn>
int lua_cpp_trampoline( lua_State *L, Fn &&fn )
{
    try {
        return fn( L );
    } catch( const std::exception &ex ) {
        const char *msg = ex.what();
        lua_pushstring( L, msg != nullptr ? msg : "C++ exception in Lua callback" );
    }
    return lua_error( L );
}

// Message handler for lua_pcall(): appends a stack traceback to the error message, as the
// standalone `lua` interpreter does.  Memory errors bypass message handlers.
int lua_traceback_handler( lua_State *L )
{
    const char *msg = lua_tostring( L, 1 );
    if( msg == nullptr ) {
        if( luaL_callmeta( L, 1, "__tostring" ) != 0 && lua_type( L, -1 ) == LUA_TSTRING ) {
            return 1;
        }
        msg = lua_pushfstring( L, "(error object is a %s value)", luaL_typename( L, 1 ) );
    }
    luaL_traceback( L, L, msg, 1 );
    return 1;
}

// lua_pcall() with lua_traceback_handler.  The function and its nargs arguments must be on
// top of the stack; on return the stack matches a plain lua_pcall().
int pcall_with_traceback( lua_State *L, int nargs, int nresults )
{
    const int handler_idx = lua_gettop( L ) - nargs;
    lua_pushcfunction( L, lua_traceback_handler );
    lua_insert( L, handler_idx );
    const int rc = lua_pcall( L, nargs, nresults, handler_idx );
    lua_remove( L, handler_idx );
    return rc;
}

lua_runtime &runtime_from_state( lua_State *L )
{
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_runtime );
    lua_runtime *rt = static_cast<lua_runtime *>( lua_touserdata( L, -1 ) );
    lua_pop( L, 1 );
    if( rt == nullptr ) {
        throw std::runtime_error( "Lua runtime pointer missing from registry" );
    }
    return *rt;
}

std::string check_string_arg( lua_State *L, int idx, const char *arg_name )
{
    if( lua_type( L, idx ) != LUA_TSTRING ) {
        throw std::runtime_error( std::string( "expected string for " ) + arg_name );
    }
    std::size_t len = 0;
    const char *s = lua_tolstring( L, idx, &len );
    return std::string( s, len );
}

std::string optional_string_arg( lua_State *L, int idx, const char *arg_name )
{
    const int t = lua_type( L, idx );
    if( t == LUA_TNONE || t == LUA_TNIL ) {
        return {};
    }
    return check_string_arg( L, idx, arg_name );
}

double check_number_arg( lua_State *L, int idx, const char *arg_name )
{
    if( lua_type( L, idx ) != LUA_TNUMBER ) {
        throw std::runtime_error( std::string( "expected number for " ) + arg_name );
    }
    return static_cast<double>( lua_tonumber( L, idx ) );
}

int check_int_arg( lua_State *L, int idx, const char *arg_name )
{
    if( lua_type( L, idx ) != LUA_TNUMBER ) {
        throw std::runtime_error( std::string( "expected integer for " ) + arg_name );
    }
    // lua_tointegerx() accepts integers and floats with an exact integer value (2.0), and
    // fails for 2.5 or values outside lua_Integer, where lua_tointeger() returns 0.
    int is_integral = 0;
    const lua_Integer val = lua_tointegerx( L, idx, &is_integral );
    if( is_integral == 0 || val < std::numeric_limits<int>::min() ||
        val > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( std::string( "expected integer for " ) + arg_name + ", got " +
                                  std::to_string( static_cast<double>( lua_tonumber( L, idx ) ) ) );
    }
    return static_cast<int>( val );
}

void push_position( lua_State *L, const tripoint_abs_ms &pt )
{
    lua_createtable( L, 0, 3 );
    lua_pushinteger( L, pt.x() );
    lua_setfield( L, -2, "x" );
    lua_pushinteger( L, pt.y() );
    lua_setfield( L, -2, "y" );
    lua_pushinteger( L, pt.z() );
    lua_setfield( L, -2, "z" );
}

void push_diag_value_impl( lua_State *L, const diag_value::impl_t &data, int depth )
{
    if( depth > max_table_depth ) {
        throw std::runtime_error( "diag_value nesting limit exceeded" );
    }
    // Each level of nesting holds a table on the stack; Lua guarantees only LUA_MINSTACK slots.
    if( !lua_checkstack( L, 4 ) ) {
        throw std::runtime_error( "Lua stack exhausted converting a diag_value" );
    }
    std::visit( overloaded{
        [L]( std::monostate const & )
        {
            lua_pushnil( L );
        },
        [L]( double v )
        {
            lua_pushnumber( L, static_cast<lua_Number>( v ) );
        },
        [L]( std::string const & s )
        {
            lua_pushlstring( L, s.data(), s.size() );
        },
        [L, depth]( diag_array const & arr )
        {
            lua_createtable( L, static_cast<int>( arr.size() ), 0 );
            int i = 1;
            for( const diag_value &elem : arr ) {
                push_diag_value_impl( L, elem.data, depth + 1 );
                lua_rawseti( L, -2, i++ );
            }
        },
        [L]( tripoint_abs_ms const & pt )
        {
            push_position( L, pt );
        },
        [L, depth]( diag_value::legacy_value const & lv )
        {
            if( lv.converted ) {
                push_diag_value_impl( L, *lv.converted, depth + 1 );
            } else {
                lua_pushlstring( L, lv.val.data(), lv.val.size() );
            }
        }
    }, data );
}

void push_diag_value( lua_State *L, const diag_value &val )
{
    push_diag_value_impl( L, val.data, 0 );
}

// A table whose only keys are x, y and z, each a whole number, is an absolute map position:
// the shape push_diag_value() and event fields give positions in.  Returns false for any
// other table, including the empty one.
bool lua_table_to_position( lua_State *L, int abs_idx, tripoint_abs_ms &out )
{
    int keys = 0;
    lua_pushnil( L );
    while( lua_next( L, abs_idx ) != 0 ) {
        lua_pop( L, 1 );
        ++keys;
        if( lua_type( L, -1 ) != LUA_TSTRING || keys > 3 ) {
            lua_pop( L, 1 );
            return false;
        }
    }
    if( keys != 3 ) {
        return false;
    }
    std::array<int, 3> coords{};
    const std::array<const char *, 3> names = { "x", "y", "z" };
    for( std::size_t i = 0; i < names.size(); ++i ) {
        // Raw access and a number check: no __index lookups, and no "1" coerced to 1.
        lua_pushstring( L, names[i] );
        lua_rawget( L, abs_idx );
        int is_integral = 0;
        const lua_Integer v = lua_type( L, -1 ) == LUA_TNUMBER ? lua_tointegerx( L, -1, &is_integral ) : 0;
        lua_pop( L, 1 );
        if( is_integral == 0 || v < std::numeric_limits<int>::min() ||
            v > std::numeric_limits<int>::max() ) {
            return false;
        }
        coords[i] = static_cast<int>( v );
    }
    out = tripoint_abs_ms( coords[0], coords[1], coords[2] );
    return true;
}

diag_value lua_to_diag_value( lua_State *L, int idx, int depth = 0 )
{
    if( depth > max_table_depth ) {
        throw std::runtime_error( "Lua table nesting limit exceeded" );
    }
    if( !lua_checkstack( L, 4 ) ) {
        throw std::runtime_error( "Lua stack exhausted converting a Lua value" );
    }
    const int abs_idx = lua_absindex( L, idx );
    const int t = lua_type( L, abs_idx );
    switch( t ) {
        case LUA_TNONE:
        case LUA_TNIL:
            return diag_value{};
        case LUA_TBOOLEAN:
            return diag_value{ lua_toboolean( L, abs_idx ) ? 1.0 : 0.0 };
        case LUA_TNUMBER:
            return diag_value{ static_cast<double>( lua_tonumber( L, abs_idx ) ) };
        case LUA_TSTRING: {
            std::size_t len = 0;
            const char *s = lua_tolstring( L, abs_idx, &len );
            return diag_value{ std::string( s, len ) };
        }
        case LUA_TTABLE: {
            tripoint_abs_ms pos;
            if( lua_table_to_position( L, abs_idx, pos ) ) {
                return diag_value{ pos };
            }
            const lua_Integer n = static_cast<lua_Integer>( lua_rawlen( L, abs_idx ) );
            // Verify table has only 1..n integer keys (or is empty).
            lua_Integer count = 0;
            lua_pushnil( L );
            while( lua_next( L, abs_idx ) != 0 ) {
                lua_pop( L, 1 );
                if( !lua_isinteger( L, -1 ) ) {
                    lua_pop( L, 1 );
                    throw std::runtime_error(
                        "diag_value tables must be 1-indexed arrays or { x, y, z } positions" );
                }
                const lua_Integer k = lua_tointeger( L, -1 );
                if( k < 1 || k > n ) {
                    lua_pop( L, 1 );
                    throw std::runtime_error( "diag_value array keys must be contiguous 1..N" );
                }
                ++count;
            }
            if( count != n ) {
                throw std::runtime_error( "diag_value array cannot contain holes" );
            }
            diag_array arr;
            arr.reserve( static_cast<std::size_t>( n ) );
            for( lua_Integer i = 1; i <= n; ++i ) {
                lua_rawgeti( L, abs_idx, i );
                diag_value elem = lua_to_diag_value( L, -1, depth + 1 );
                lua_pop( L, 1 );
                arr.emplace_back( std::move( elem ) );
            }
            return diag_value{ std::move( arr ) };
        }
        default:
            throw std::runtime_error( std::string( "unsupported Lua type for diag_value: " ) +
                                      lua_typename( L, t ) );
    }
}

void push_arg_map( lua_State *L, const arg_map &args )
{
    lua_createtable( L, 0, static_cast<int>( args.size() ) );
    for( const auto &kv : args ) {
        lua_pushlstring( L, kv.first.data(), kv.first.size() );
        push_diag_value( L, kv.second );
        lua_rawset( L, -3 );
    }
}

void push_context_table( lua_State *L, const global_variables::impl_t &ctx )
{
    lua_createtable( L, 0, static_cast<int>( ctx.size() ) );
    for( const auto &kv : ctx ) {
        lua_pushlstring( L, kv.first.data(), kv.first.size() );
        push_diag_value( L, kv.second );
        lua_rawset( L, -3 );
    }
}

global_variables::impl_t read_vars_table( lua_State *L, int idx )
{
    global_variables::impl_t out;
    const int t = lua_type( L, idx );
    if( t == LUA_TNONE || t == LUA_TNIL ) {
        return out;
    }
    if( t != LUA_TTABLE ) {
        throw std::runtime_error( "expected table for vars argument" );
    }
    const int abs_idx = lua_absindex( L, idx );
    lua_pushnil( L );
    while( lua_next( L, abs_idx ) != 0 ) {
        if( lua_type( L, -2 ) != LUA_TSTRING ) {
            lua_pop( L, 2 );
            throw std::runtime_error( "vars table keys must be strings" );
        }
        std::size_t klen = 0;
        const char *kstr = lua_tolstring( L, -2, &klen );
        std::string key( kstr, klen );
        diag_value val = lua_to_diag_value( L, -1 );
        lua_pop( L, 1 );
        if( !val.is_empty() ) {
            out[std::move( key )] = std::move( val );
        }
    }
    return out;
}

lua_ctx_ud *check_ctx( lua_State *L, int idx = 1 )
{
    lua_ctx_ud *ud = static_cast<lua_ctx_ud *>( luaL_testudata( L, idx, mt_context ) );
    if( ud == nullptr ) {
        throw std::runtime_error( "expected cata.context handle" );
    }
    lua_runtime &rt = runtime_from_state( L );
    if( !rt.is_scope_active( ud->scope_id ) || ud->const_d == nullptr ) {
        throw std::runtime_error( "attempted to use expired cata.context handle outside callback" );
    }
    return ud;
}

lua_ctx_ud *check_action_ctx( lua_State *L, int idx = 1 )
{
    lua_ctx_ud *ud = check_ctx( L, idx );
    if( ud->is_query || ud->mut_d == nullptr ) {
        throw std::runtime_error( "mutating or RNG operation is not allowed in a query context" );
    }
    return ud;
}

lua_talker_ud *check_talker( lua_State *L, int idx = 1 )
{
    lua_talker_ud *ud = static_cast<lua_talker_ud *>( luaL_testudata( L, idx, mt_talker ) );
    if( ud == nullptr ) {
        throw std::runtime_error( "expected cata.talker handle" );
    }
    lua_runtime &rt = runtime_from_state( L );
    if( !rt.is_scope_active( ud->scope_id ) || ud->const_t == nullptr ) {
        throw std::runtime_error( "attempted to use expired cata.talker handle outside callback" );
    }
    if( ud->generation != 0 && ud->generation != rt.creature_generation ) {
        throw std::runtime_error(
            "creature handle from ctx:creatures() used after ctx:run_eoc(); call ctx:creatures() again" );
    }
    return ud;
}

lua_talker_ud *check_action_talker( lua_State *L, int idx = 1 )
{
    lua_talker_ud *ud = check_talker( L, idx );
    if( ud->is_query || ud->mut_t == nullptr ) {
        throw std::runtime_error( "mutating talker operation is not allowed in a query context" );
    }
    return ud;
}

void push_context_ud( lua_State *L, std::uint64_t scope_id, dialogue *mut_d,
                      const_dialogue const *const_d, bool is_query )
{
    lua_ctx_ud *ud = static_cast<lua_ctx_ud *>( lua_newuserdatauv( L, sizeof( lua_ctx_ud ), 0 ) );
    ud->scope_id = scope_id;
    ud->mut_d = mut_d;
    ud->const_d = const_d;
    ud->is_query = is_query;
    luaL_setmetatable( L, mt_context );
}

void push_talker_ud( lua_State *L, std::uint64_t scope_id, talker *mut_t,
                     const_talker const *const_t, bool is_query, std::uint64_t generation = 0 )
{
    lua_talker_ud *ud =
        static_cast<lua_talker_ud *>( lua_newuserdatauv( L, sizeof( lua_talker_ud ), 0 ) );
    ud->scope_id = scope_id;
    ud->mut_t = mut_t;
    ud->const_t = const_t;
    ud->is_query = is_query;
    ud->generation = generation;
    luaL_setmetatable( L, mt_talker );
}

// ---------- cata.talker methods ----------

int talker_get_var( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string key = check_string_arg( s, 2, "key" );
        const diag_value *val = ud->const_t->maybe_get_value( key );
        if( val == nullptr ) {
            lua_pushnil( s );
        } else {
            push_diag_value( s, *val );
        }
        return 1;
    } );
}

int talker_set_var( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_action_talker( s, 1 );
        const std::string key = check_string_arg( s, 2, "key" );
        if( lua_isnoneornil( s, 3 ) ) {
            ud->mut_t->remove_value( key );
        } else {
            ud->mut_t->set_value( key, lua_to_diag_value( s, 3 ) );
        }
        return 0;
    } );
}

int talker_has_trait( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "trait_id" );
        const trait_id tid( id_str );
        lua_pushboolean( s, tid.is_valid() && ud->const_t->has_trait( tid ) ? 1 : 0 );
        return 1;
    } );
}

int talker_has_flag( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "flag_id" );
        lua_pushboolean( s, ud->const_t->has_flag( json_character_flag( id_str ) ) ? 1 : 0 );
        return 1;
    } );
}

// The body part named by a talker method's optional bodypart argument: none when empty.
bodypart_id check_bodypart( const std::string &bp_str )
{
    if( bp_str.empty() ) {
        return bodypart_str_id::NULL_ID().id();
    }
    const bodypart_str_id bp( bp_str );
    if( !bp.is_valid() ) {
        throw std::runtime_error( "unknown bodypart id: " + bp_str );
    }
    return bp.id();
}

int talker_has_effect( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "effect_id" );
        const std::string bp_str = optional_string_arg( s, 3, "bodypart" );
        const efftype_id eid( id_str );
        const bodypart_id bp = check_bodypart( bp_str );
        lua_pushboolean( s, eid.is_valid() && ud->const_t->has_effect( eid, bp ) ? 1 : 0 );
        return 1;
    } );
}

int talker_effect_intensity( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "effect_id" );
        const std::string bp_str = optional_string_arg( s, 3, "bodypart" );
        const efftype_id eid( id_str );
        const bodypart_id bp = check_bodypart( bp_str );
        if( !eid.is_valid() ) {
            lua_pushinteger( s, -1 );
            return 1;
        }
        const effect eff = ud->const_t->get_effect( eid, bp );
        lua_pushinteger( s, eff.is_null() ? -1 : eff.get_intensity() );
        return 1;
    } );
}

int talker_vitamin( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "vitamin_id" );
        const vitamin_id vid( id_str );
        if( !vid.is_valid() ) {
            throw std::runtime_error( "unknown vitamin id: " + id_str );
        }
        const Character *chr = ud->const_t->get_const_character();
        lua_pushinteger( s, chr != nullptr ? chr->vitamin_get( vid ) : 0 );
        return 1;
    } );
}

int talker_has_bionic( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "bionic_id" );
        const bionic_id bid( id_str );
        lua_pushboolean( s, bid.is_valid() && ud->const_t->has_bionic( bid ) ? 1 : 0 );
        return 1;
    } );
}

int talker_skill( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "skill_id" );
        const skill_id sid( id_str );
        if( !sid.is_valid() ) {
            throw std::runtime_error( "unknown skill id: " + id_str );
        }
        lua_pushinteger( s, ud->const_t->get_skill_level( sid ) );
        return 1;
    } );
}

int talker_spell_level( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "spell_id" );
        const spell_id sid( id_str );
        if( !sid.is_valid() ) {
            throw std::runtime_error( "unknown spell id: " + id_str );
        }
        lua_pushinteger( s, ud->const_t->get_spell_level( sid ) );
        return 1;
    } );
}

int talker_power_j( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        lua_pushnumber( s, static_cast<lua_Number>( units::to_joule( ud->const_t->power_cur() ) ) );
        return 1;
    } );
}

int talker_pain( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        lua_pushinteger( s, ud->const_t->pain_cur() );
        return 1;
    } );
}

// The current value of "strength", "dexterity", "intelligence" or "perception".
int talker_stat( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string stat = check_string_arg( s, 2, "stat" );
        int value = 0;
        if( stat == "strength" ) {
            value = ud->const_t->str_cur();
        } else if( stat == "dexterity" ) {
            value = ud->const_t->dex_cur();
        } else if( stat == "intelligence" ) {
            value = ud->const_t->int_cur();
        } else if( stat == "perception" ) {
            value = ud->const_t->per_cur();
        } else {
            throw std::runtime_error( "unknown stat: " + stat );
        }
        lua_pushinteger( s, value );
        return 1;
    } );
}

int talker_highest_spell_level( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        lua_pushinteger( s, ud->const_t->get_highest_spell_level() );
        return 1;
    } );
}

// The levels of every known spell of a class, added up.
int talker_spell_level_sum( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "spell_class" );
        const trait_id spell_class( id_str );
        if( !spell_class.is_valid() || spell_class.is_null() ) {
            throw std::runtime_error( "unknown spell class: " + id_str );
        }
        lua_pushinteger( s, ud->const_t->get_spell_sum( spell_class, 0 ) );
        return 1;
    } );
}

int talker_has_proficiency( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "proficiency_id" );
        const proficiency_id pid( id_str );
        if( !pid.is_valid() ) {
            throw std::runtime_error( "unknown proficiency id: " + id_str );
        }
        lua_pushboolean( s, ud->const_t->knows_proficiency( pid ) ? 1 : 0 );
        return 1;
    } );
}

// Whether a character knows the recipe by heart; false for anything else.
int talker_knows_recipe( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "recipe_id" );
        const recipe_id rid( id_str );
        if( !rid.is_valid() ) {
            throw std::runtime_error( "unknown recipe id: " + id_str );
        }
        const Character *chr = ud->const_t->get_const_character();
        lua_pushboolean( s, chr != nullptr && chr->knows_recipe( &rid.obj() ) ? 1 : 0 );
        return 1;
    } );
}

// The character id of a character or NPC, as event fields give it; nil for a monster or any
// other talker that is not a character.
int talker_id( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        if( ud->const_t->get_const_character() == nullptr ) {
            lua_pushnil( s );
        } else {
            lua_pushinteger( s, ud->const_t->getID().get_value() );
        }
        return 1;
    } );
}

int talker_pos( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        push_position( s, ud->const_t->pos_abs() );
        return 1;
    } );
}

// The creature behind a talker, or an error for an item, furniture or other non-creature.
const Creature &check_creature( const lua_talker_ud *ud, const char *method )
{
    const Creature *c = ud->const_t->get_const_creature();
    if( c == nullptr ) {
        throw std::runtime_error( std::string( method ) + " needs a creature talker" );
    }
    return *c;
}

int talker_kind( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const Creature *c = ud->const_t->get_const_creature();
        if( c == nullptr ) {
            lua_pushstring( s, "other" );
        } else if( c->is_avatar() ) {
            lua_pushstring( s, "avatar" );
        } else if( c->is_npc() ) {
            lua_pushstring( s, "npc" );
        } else if( c->is_monster() ) {
            lua_pushstring( s, "monster" );
        } else {
            lua_pushstring( s, "other" );
        }
        return 1;
    } );
}

int talker_monster_type( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const monster *mon = ud->const_t->get_const_monster();
        if( mon == nullptr ) {
            lua_pushnil( s );
        } else {
            const std::string &id = mon->type->id.str();
            lua_pushlstring( s, id.data(), id.size() );
        }
        return 1;
    } );
}

int talker_is_hallucination( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_talker_ud *ud = check_talker( s, 1 );
        const Creature *c = ud->const_t->get_const_creature();
        lua_pushboolean( s, c != nullptr && c->is_hallucination() ? 1 : 0 );
        return 1;
    } );
}

int talker_hp_fraction( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const Creature &c = check_creature( check_talker( s, 1 ), "hp_fraction()" );
        const int hp_max = c.get_hp_max();
        lua_pushnumber( s, hp_max > 0 ? std::clamp( static_cast<double>( c.get_hp() ) / hp_max, 0.0,
                        1.0 ) : 0.0 );
        return 1;
    } );
}

int talker_attitude_to( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const Creature &self = check_creature( check_talker( s, 1 ), "attitude_to()" );
        const Creature &other = check_creature( check_talker( s, 2 ), "attitude_to()" );
        switch( self.attitude_to( other ) ) {
            case Creature::Attitude::HOSTILE:
                lua_pushstring( s, "hostile" );
                break;
            case Creature::Attitude::FRIENDLY:
                lua_pushstring( s, "friendly" );
                break;
            case Creature::Attitude::NEUTRAL:
            case Creature::Attitude::ANY:
            default:
                lua_pushstring( s, "neutral" );
                break;
        }
        return 1;
    } );
}

// ---------- cata.context methods ----------

int ctx_is_query( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_ctx( s, 1 );
        lua_pushboolean( s, ud->is_query ? 1 : 0 );
        return 1;
    } );
}

int ctx_has_alpha( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_ctx( s, 1 );
        lua_pushboolean( s, ud->const_d->has_actor( false ) ? 1 : 0 );
        return 1;
    } );
}

int ctx_has_beta( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_ctx( s, 1 );
        lua_pushboolean( s, ud->const_d->has_actor( true ) ? 1 : 0 );
        return 1;
    } );
}

int ctx_get_actor_impl( lua_State *L, bool is_beta )
{
    return lua_cpp_trampoline( L, [is_beta]( lua_State * s ) {
        lua_ctx_ud *ud = check_ctx( s, 1 );
        if( !ud->const_d->has_actor( is_beta ) ) {
            lua_pushnil( s );
            return 1;
        }
        talker *mut_t = ( !ud->is_query && ud->mut_d != nullptr ) ? ud->mut_d->actor( is_beta ) : nullptr;
        const_talker const *const_t = ud->const_d->const_actor( is_beta );
        push_talker_ud( s, ud->scope_id, mut_t, const_t, ud->is_query );
        return 1;
    } );
}

int ctx_u( lua_State *L )
{
    return ctx_get_actor_impl( L, false );
}

int ctx_npc( lua_State *L )
{
    return ctx_get_actor_impl( L, true );
}

int ctx_get_context( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_ctx( s, 1 );
        const std::string key = check_string_arg( s, 2, "key" );
        const diag_value *val = ud->const_d->maybe_get_value( key );
        if( val == nullptr ) {
            lua_pushnil( s );
        } else {
            push_diag_value( s, *val );
        }
        return 1;
    } );
}

int ctx_set_context( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_action_ctx( s, 1 );
        const std::string key = check_string_arg( s, 2, "key" );
        if( lua_isnoneornil( s, 3 ) ) {
            ud->mut_d->remove_value( key );
        } else {
            ud->mut_d->set_value( key, lua_to_diag_value( s, 3 ) );
        }
        return 0;
    } );
}

int ctx_get_global( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const std::string key = check_string_arg( s, 2, "key" );
        const diag_value *val = get_globals().maybe_get_global_value( key );
        if( val == nullptr ) {
            lua_pushnil( s );
        } else {
            push_diag_value( s, *val );
        }
        return 1;
    } );
}

int ctx_set_global( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_action_ctx( s, 1 );
        const std::string key = check_string_arg( s, 2, "key" );
        if( lua_isnoneornil( s, 3 ) ) {
            get_globals().remove_global_value( key );
        } else {
            get_globals().set_global_value( key, lua_to_diag_value( s, 3 ) );
        }
        return 0;
    } );
}

int ctx_test_eoc( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_ctx( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "eoc_id" );
        const effect_on_condition_id eoc_id( id_str );
        if( !eoc_id.is_valid() ) {
            throw std::runtime_error( "invalid effect_on_condition id: " + id_str );
        }
        const global_variables::impl_t overrides = read_vars_table( s, 3 );
        bool passed = false;
        if( overrides.empty() ) {
            passed = eoc_id->test_condition( *ud->const_d );
        } else {
            const_dialogue d_copy( *ud->const_d );
            for( const auto &kv : overrides ) {
                d_copy.set_value( kv.first, kv.second );
            }
            passed = eoc_id->test_condition( d_copy );
        }
        lua_pushboolean( s, passed ? 1 : 0 );
        return 1;
    } );
}

int ctx_run_eoc( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_action_ctx( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "eoc_id" );
        const effect_on_condition_id eoc_id( id_str );
        if( !eoc_id.is_valid() ) {
            throw std::runtime_error( "invalid effect_on_condition id: " + id_str );
        }
        const global_variables::impl_t overrides = read_vars_table( s, 3 );
        // The EoC may kill or move creatures, so earlier ctx:creatures() handles expire, and
        // the talkers behind them, which no handle can reach any more, are freed.
        lua_runtime &rt = runtime_from_state( s );
        ++rt.creature_generation;
        rt.scoped_talkers.clear();
        dialogue d_call( *ud->mut_d );
        for( const auto &kv : overrides ) {
            d_call.set_value( kv.first, kv.second );
        }
        global_variables::impl_t out_ctx;
        const bool activated = eoc_id->activate_with_context_out( d_call, out_ctx );
        lua_pushboolean( s, activated ? 1 : 0 );
        push_context_table( s, out_ctx );
        return 2;
    } );
}

int ctx_queue_eoc( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_action_ctx( s, 1 );
        const std::string id_str = check_string_arg( s, 2, "eoc_id" );
        const double seconds = check_number_arg( s, 3, "seconds" );
        const effect_on_condition_id eoc_id( id_str );
        if( !eoc_id.is_valid() ) {
            throw std::runtime_error( "invalid effect_on_condition id: " + id_str );
        }
        if( !ud->mut_d->has_actor( false ) ) {
            throw std::runtime_error( "queue_eoc requires an alpha character talker" );
        }
        Character *chr = ud->mut_d->actor( false )->get_character();
        if( chr == nullptr ) {
            throw std::runtime_error( "queue_eoc requires alpha talker to be a Character" );
        }
        global_variables::impl_t queued_ctx = ud->mut_d->get_context();
        const global_variables::impl_t overrides = read_vars_table( s, 4 );
        for( const auto &kv : overrides ) {
            queued_ctx[kv.first] = kv.second;
        }
        if( !std::isfinite( seconds ) ) {
            throw std::runtime_error( "queue_eoc seconds must be a finite number" );
        }
        // Clamped before the cast: a double beyond int's range does not convert.
        const double clamped = std::clamp( seconds, 0.0,
                                           static_cast<double>( std::numeric_limits<int>::max() ) );
        const time_duration dur = time_duration::from_seconds( static_cast<int>( clamped ) );
        effect_on_conditions::queue_effect_on_condition( dur, eoc_id, *chr, queued_ctx );
        return 0;
    } );
}

int ctx_rng_int( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_action_ctx( s, 1 );
        const int lo = check_int_arg( s, 2, "lo" );
        const int hi = check_int_arg( s, 3, "hi" );
        lua_pushinteger( s, rng( lo, hi ) );
        return 1;
    } );
}

int ctx_rng_float( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_action_ctx( s, 1 );
        const double lo = check_number_arg( s, 2, "lo" );
        const double hi = check_number_arg( s, 3, "hi" );
        lua_pushnumber( s, static_cast<lua_Number>( rng_float( lo, hi ) ) );
        return 1;
    } );
}

int ctx_x_in_y( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_action_ctx( s, 1 );
        const double x = check_number_arg( s, 2, "x" );
        const double y = check_number_arg( s, 3, "y" );
        lua_pushboolean( s, x_in_y( x, y ) ? 1 : 0 );
        return 1;
    } );
}

int ctx_one_in( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_action_ctx( s, 1 );
        const int n = check_int_arg( s, 2, "n" );
        lua_pushboolean( s, one_in( n ) ? 1 : 0 );
        return 1;
    } );
}

game_message_type message_type_from_name( const std::string &name )
{
    static const std::unordered_map<std::string, game_message_type> types = {
        { "neutral", m_neutral }, { "good", m_good }, { "bad", m_bad }, { "mixed", m_mixed },
        { "warning", m_warning }, { "info", m_info }
    };
    const auto it = types.find( name );
    if( it == types.end() ) {
        throw std::runtime_error( "unknown message type '" + name +
                                  "' (expected neutral, good, bad, mixed, warning or info)" );
    }
    return it->second;
}

// ctx:add_msg(text [, type]): a message in the log, shown only when alpha is the avatar.
int ctx_add_msg( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_action_ctx( s, 1 );
        const std::string text = check_string_arg( s, 2, "text" );
        const std::string type_name = optional_string_arg( s, 3, "type" );
        const game_message_type type = message_type_from_name( type_name.empty() ? "neutral" :
                                       type_name );
        if( ud->mut_d->has_actor( false ) ) {
            Character *chr = ud->mut_d->actor( false )->get_character();
            if( chr != nullptr ) {
                chr->add_msg_if_player( game_message_params( type ), text );
            }
        }
        return 0;
    } );
}

// ---------- Global cata.* registration & utility functions ----------

// Stores the value at stack index 2 as registry[reg_key][name].  The calling mod's ident is
// upvalue 1 of every per-mod `cata` function.  A mod may re-register its own names (a reload,
// or a test re-running a chunk); a name already owned by another mod raises a debugmsg and is
// then replaced, so the later mod in load order wins.
// Answers queued by tests for ctx:menu(), and the last menu shown, so tests never need a
// screen.  While test answers are active, a menu with no answer left raises an error.
struct menu_test_state {
    bool active = false;
    std::vector<int> answers;
    menu_for_test last;
};

menu_test_state &menu_test()
{
    static menu_test_state state;
    return state;
}

constexpr std::size_t max_menu_entries = 200;

// A string field that may be absent.  With allow_false, `false` counts as absent, so
// `field = cond and "text"` works.
std::string optional_string_field( lua_State *L, int table_idx, const char *field,
                                   const std::string &where, bool allow_false = false )
{
    lua_getfield( L, table_idx, field );
    std::string out;
    const bool absent = lua_isnil( L, -1 ) ||
                        ( allow_false && lua_isboolean( L, -1 ) && !lua_toboolean( L, -1 ) );
    if( !absent ) {
        if( lua_type( L, -1 ) != LUA_TSTRING ) {
            lua_pop( L, 1 );
            throw std::runtime_error( where + "." + field + " must be a string" );
        }
        std::size_t len = 0;
        const char *str = lua_tolstring( L, -1, &len );
        out.assign( str, len );
    }
    lua_pop( L, 1 );
    return out;
}

// ctx:menu{ title = text, entries = { { text =, desc =, disabled =, key = }, ... },
//           allow_cancel = true, selected = 1 }
// Shows a list picker to the player and returns the chosen entry's index, or nil when the
// player cancels.  Returns nil without showing anything when the alpha is not the player.
// A choice refills the instruction and map budgets, since a script cannot get one without the
// player: a menu may then be shown again after each choice for as long as the player likes.
// Cancelling does not, so a script that reopens a cancelled menu for ever still ends.
// Refused in queries and inside cata.on_event() handlers.
int ctx_menu( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_action_ctx( s, 1 );
        if( runtime_from_state( s ).event_dispatch_depth > 0 ) {
            throw std::runtime_error( "ctx:menu() cannot open a menu inside a cata.on_event() handler" );
        }
        if( !lua_istable( s, 2 ) ) {
            throw std::runtime_error( "ctx:menu() expects a table" );
        }
        const int spec_idx = lua_absindex( s, 2 );

        menu_for_test shown;
        shown.title = optional_string_field( s, spec_idx, "title", "menu" );
        if( shown.title.empty() ) {
            shown.title = _( "Select an option." );
        }
        lua_getfield( s, spec_idx, "allow_cancel" );
        if( !lua_isnil( s, -1 ) && !lua_isboolean( s, -1 ) ) {
            lua_pop( s, 1 );
            throw std::runtime_error( "menu.allow_cancel must be a boolean" );
        }
        shown.allow_cancel = lua_isnil( s, -1 ) || lua_toboolean( s, -1 ) != 0;
        lua_pop( s, 1 );

        lua_getfield( s, spec_idx, "entries" );
        if( !lua_istable( s, -1 ) ) {
            throw std::runtime_error( "menu.entries must be a table of entries" );
        }
        const int entries_idx = lua_gettop( s );
        const lua_Integer count = static_cast<lua_Integer>( lua_rawlen( s, entries_idx ) );
        if( count < 1 ) {
            throw std::runtime_error( "menu.entries must hold at least one entry" );
        }
        if( static_cast<std::size_t>( count ) > max_menu_entries ) {
            throw std::runtime_error( "menu.entries holds more than " +
                                      std::to_string( max_menu_entries ) + " entries" );
        }
        bool any_enabled = false;
        std::set<int> keys_used;
        for( lua_Integer i = 1; i <= count; ++i ) {
            lua_rawgeti( s, entries_idx, i );
            const std::string where = "menu.entries[" + std::to_string( i ) + "]";
            if( !lua_istable( s, -1 ) ) {
                throw std::runtime_error( where + " must be a table" );
            }
            const int entry_idx = lua_gettop( s );
            menu_for_test::entry entry;
            entry.text = optional_string_field( s, entry_idx, "text", where );
            if( entry.text.empty() ) {
                throw std::runtime_error( where + ".text must be a non-empty string" );
            }
            entry.desc = optional_string_field( s, entry_idx, "desc", where );
            entry.disabled = optional_string_field( s, entry_idx, "disabled", where, true );
            const std::string key = optional_string_field( s, entry_idx, "key", where );
            if( !key.empty() ) {
                // ASCII only: the locale's isalnum() accepts bytes above 0x7F on Windows.
                const unsigned char c = static_cast<unsigned char>( key[0] );
                const bool ascii_alnum = ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) ||
                                         ( c >= '0' && c <= '9' );
                if( key.size() > 1 || !ascii_alnum ) {
                    throw std::runtime_error( where + ".key must be one letter or digit" );
                }
                if( !keys_used.insert( c ).second ) {
                    throw std::runtime_error( where + ".key '" + key + "' is used by an earlier entry" );
                }
            }
            entry.key = key.empty() ? MENU_AUTOASSIGN : static_cast<int>( static_cast<unsigned char>
                        ( key[0] ) );
            any_enabled = any_enabled || entry.disabled.empty();
            shown.entries.push_back( std::move( entry ) );
            lua_settop( s, entries_idx );
        }
        lua_settop( s, spec_idx );
        lua_getfield( s, spec_idx, "selected" );
        if( !lua_isnil( s, -1 ) ) {
            const int selected = check_int_arg( s, lua_gettop( s ), "menu.selected" );
            if( selected < 1 ) {
                throw std::runtime_error( "menu.selected must be 1 or more" );
            }
            // A list that got shorter since the last time opens on its last entry.
            shown.selected = std::min( selected, static_cast<int>( shown.entries.size() ) );
        }
        lua_settop( s, spec_idx );
        if( !any_enabled && !shown.allow_cancel ) {
            throw std::runtime_error( "menu has no enabled entry and cannot be cancelled" );
        }

        // Only the player sees menus.  An NPC or monster alpha gets no choice.
        if( !ud->mut_d->has_actor( false ) ) {
            lua_pushnil( s );
            return 1;
        }
        const Character *chr = ud->mut_d->actor( false )->get_const_character();
        if( chr == nullptr || !chr->is_avatar() ) {
            lua_pushnil( s );
            return 1;
        }

        menu_test_state &test = menu_test();
        if( test.active ) {
            test.last = shown;
            if( test.answers.empty() ) {
                throw std::runtime_error( "ctx:menu() opened with no test answer queued" );
            }
            const int answer = test.answers.front();
            test.answers.erase( test.answers.begin() );
            if( answer < 1 || answer > static_cast<int>( shown.entries.size() ) ||
                !shown.entries[answer - 1].disabled.empty() ) {
                if( !shown.allow_cancel ) {
                    throw std::runtime_error( "test answer " + std::to_string( answer ) +
                                              " is not an enabled entry, and the menu cannot be cancelled" );
                }
                lua_pushnil( s );
            } else {
                runtime_from_state( s ).refill_budgets();
                lua_pushinteger( s, answer );
            }
            return 1;
        }
        if( test_mode ) {
            // uilist asserts outside test mode; fail the script instead of the test binary.
            throw std::runtime_error( "ctx:menu() in a test needs cata_lua::set_menu_answers_for_test()" );
        }

        uilist menu;
        menu.text = shown.title;
        menu.allow_cancel = shown.allow_cancel;
        menu.hilight_disabled = true;
        for( std::size_t i = 0; i < shown.entries.size(); ++i ) {
            const menu_for_test::entry &entry = shown.entries[i];
            std::string desc = entry.desc;
            if( !entry.disabled.empty() ) {
                desc += desc.empty() ? entry.disabled : "\n" + entry.disabled;
            }
            menu.desc_enabled = menu.desc_enabled || !desc.empty();
            // A disabled entry takes no key: uilist skips it in the keymap but would still draw it.
            const int key = entry.disabled.empty() ? entry.key : MENU_AUTOASSIGN;
            menu.entries.emplace_back( static_cast<int>( i ) + 1, entry.disabled.empty(), key,
                                       entry.text, string_join( foldstring( desc, 60 ), "\n" ) );
        }
        if( shown.selected > 0 ) {
            menu.set_selected( shown.selected - 1 );
        }
        menu.query();
        if( menu.ret < 1 || menu.ret > static_cast<int>( shown.entries.size() ) ) {
            lua_pushnil( s );
        } else {
            runtime_from_state( s ).refill_budgets();
            lua_pushinteger( s, menu.ret );
        }
        return 1;
    } );
}

void register_named_value( lua_State *s, const char *reg_key, const char *owner_key,
                           const char *what, const std::string &name )
{
    const std::string mod_ident = check_string_arg( s, lua_upvalueindex( 1 ), "mod_ident" );
    lua_getfield( s, LUA_REGISTRYINDEX, owner_key );
    lua_pushlstring( s, name.data(), name.size() );
    lua_rawget( s, -2 );
    if( lua_type( s, -1 ) == LUA_TSTRING ) {
        std::size_t len = 0;
        const char *prev = lua_tolstring( s, -1, &len );
        const std::string prev_owner( prev, len );
        if( prev_owner != mod_ident ) {
            debugmsg( "Lua %s '%s' registered by mod '%s' replaces the one registered by mod '%s'",
                      what, name, mod_ident, prev_owner );
        }
    }
    lua_pop( s, 1 );
    lua_pushlstring( s, name.data(), name.size() );
    lua_pushlstring( s, mod_ident.data(), mod_ident.size() );
    lua_rawset( s, -3 );
    lua_pop( s, 1 );

    lua_getfield( s, LUA_REGISTRYINDEX, reg_key );
    lua_pushlstring( s, name.data(), name.size() );
    lua_pushvalue( s, 2 );
    lua_rawset( s, -3 );
    lua_pop( s, 1 );
}

// ---------- map and creature queries (cata.context methods, read-only) ----------

tripoint_abs_ms check_position_arg( lua_State *L, int idx, const char *arg_name )
{
    tripoint_abs_ms pos;
    if( lua_type( L, idx ) != LUA_TTABLE || !lua_table_to_position( L, lua_absindex( L, idx ), pos ) ) {
        throw std::runtime_error( std::string( "expected position { x, y, z } for " ) + arg_name );
    }
    return pos;
}

int check_radius_arg( lua_State *L, int idx, const char *arg_name )
{
    const int r = check_int_arg( L, idx, arg_name );
    if( r < 0 || r > max_query_radius ) {
        throw std::runtime_error( std::string( arg_name ) + " must be from 0 to " +
                                  std::to_string( max_query_radius ) + ", got " + std::to_string( r ) );
    }
    return r;
}

// rl_dist() for any two positions a script can name.  rl_dist() works in int and overflows
// for points more than about 46,000 tiles apart; this works in 64 bits and gives the same
// answer for every distance that rl_dist() gets right.
std::int64_t query_distance( const tripoint_abs_ms &a, const tripoint_abs_ms &b )
{
    const std::int64_t dx = std::abs( static_cast<std::int64_t>( a.x() ) - b.x() );
    const std::int64_t dy = std::abs( static_cast<std::int64_t>( a.y() ) - b.y() );
    const std::int64_t dz = std::abs( static_cast<std::int64_t>( a.z() ) - b.z() );
    if( trigdist ) {
        const double sum = static_cast<double>( dx ) * dx + static_cast<double>( dy ) * dy +
                           static_cast<double>( dz ) * dz;
        // trig_dist() returns a float that rl_dist() truncates.
        return static_cast<std::int64_t>( static_cast<float>( std::sqrt( sum ) ) );
    }
    return std::max( { dx, dy, dz } );
}

// The position's place in the loaded map, or nothing outside it.  The offset is worked out
// in 64 bits, since map::get_bub() overflows for positions near the int limits.
std::optional<tripoint_bub_ms> to_loaded( const map &here, const tripoint_abs_ms &p )
{
    const tripoint_abs_ms origin = here.get_abs( tripoint_bub_ms::zero );
    const std::int64_t x = static_cast<std::int64_t>( p.x() ) - origin.x();
    const std::int64_t y = static_cast<std::int64_t>( p.y() ) - origin.y();
    if( x < 0 || y < 0 || x > std::numeric_limits<int>::max() ||
        y > std::numeric_limits<int>::max() ) {
        return std::nullopt;
    }
    const tripoint_bub_ms bub( static_cast<int>( x ), static_cast<int>( y ), p.z() );
    if( !here.inbounds( bub ) ) {
        return std::nullopt;
    }
    return bub;
}

// Takes `tiles` from the current call's map query budget.
void spend_map_budget( lua_State *L, std::int64_t tiles )
{
    lua_runtime &rt = runtime_from_state( L );
    tiles = std::max<std::int64_t>( tiles, 0 );
    if( tiles > rt.map_budget_remaining ) {
        rt.map_budget_remaining = 0;
        throw std::runtime_error( "map query budget (" + std::to_string( rt.map_budget_limit ) +
                                  " tiles per call) exceeded" );
    }
    rt.map_budget_remaining -= static_cast<int>( tiles );
}

// The position's place in the loaded map, or nothing outside it.
std::optional<tripoint_bub_ms> loaded_tile( lua_State *L, int idx, const char *arg_name )
{
    const tripoint_abs_ms pos = check_position_arg( L, idx, arg_name );
    spend_map_budget( L, 1 );
    return to_loaded( get_map(), pos );
}

int ctx_ter( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const std::optional<tripoint_bub_ms> p = loaded_tile( s, 2, "pos" );
        if( !p ) {
            lua_pushnil( s );
            return 1;
        }
        const std::string &id = get_map().ter( *p ).id().str();
        lua_pushlstring( s, id.data(), id.size() );
        return 1;
    } );
}

int ctx_furn( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const std::optional<tripoint_bub_ms> p = loaded_tile( s, 2, "pos" );
        const furn_id f = p ? get_map().furn( *p ) : furn_id();
        if( !f ) {
            lua_pushnil( s );
            return 1;
        }
        const std::string &id = f.id().str();
        lua_pushlstring( s, id.data(), id.size() );
        return 1;
    } );
}

int ctx_fields( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const std::optional<tripoint_bub_ms> p = loaded_tile( s, 2, "pos" );
        lua_newtable( s );
        if( !p ) {
            return 1;
        }
        lua_Integer n = 0;
        for( const auto &entry : get_map().field_at( *p ) ) {
            const field_entry &fe = entry.second;
            if( !fe.is_field_alive() ) {
                continue;
            }
            lua_createtable( s, 0, 3 );
            const std::string &id = fe.get_field_type().id().str();
            lua_pushlstring( s, id.data(), id.size() );
            lua_setfield( s, -2, "id" );
            lua_pushinteger( s, fe.get_field_intensity() );
            lua_setfield( s, -2, "intensity" );
            lua_pushboolean( s, fe.is_dangerous() ? 1 : 0 );
            lua_setfield( s, -2, "dangerous" );
            lua_rawseti( s, -2, ++n );
        }
        return 1;
    } );
}

int ctx_has_flag( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        check_position_arg( s, 2, "pos" );
        const std::string flag = check_string_arg( s, 3, "flag" );
        const std::optional<tripoint_bub_ms> p = loaded_tile( s, 2, "pos" );
        lua_pushboolean( s, p && get_map().has_flag( flag, *p ) ? 1 : 0 );
        return 1;
    } );
}

int ctx_move_cost( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const std::optional<tripoint_bub_ms> p = loaded_tile( s, 2, "pos" );
        lua_pushinteger( s, p ? get_map().move_cost( *p ) : 0 );
        return 1;
    } );
}

int ctx_passable( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const std::optional<tripoint_bub_ms> p = loaded_tile( s, 2, "pos" );
        lua_pushboolean( s, p && get_map().passable( *p ) ? 1 : 0 );
        return 1;
    } );
}

int ctx_has_floor( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const std::optional<tripoint_bub_ms> p = loaded_tile( s, 2, "pos" );
        lua_pushboolean( s, p && get_map().has_floor_or_support( *p ) ? 1 : 0 );
        return 1;
    } );
}

int ctx_distance( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const tripoint_abs_ms a = check_position_arg( s, 2, "from" );
        const tripoint_abs_ms b = check_position_arg( s, 3, "to" );
        lua_pushinteger( s, query_distance( a, b ) );
        return 1;
    } );
}

int ctx_sees( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const tripoint_abs_ms from = check_position_arg( s, 2, "from" );
        const tripoint_abs_ms to = check_position_arg( s, 3, "to" );
        const int range = lua_isnoneornil( s, 4 ) ? max_query_radius : check_radius_arg( s, 4, "range" );
        const std::int64_t dist = query_distance( from, to );
        // A line of sight visits about one tile per step, up to the range.
        spend_map_budget( s, 1 + std::min<std::int64_t>( dist, range ) );
        const map &here = get_map();
        const std::optional<tripoint_bub_ms> f = to_loaded( here, from );
        const std::optional<tripoint_bub_ms> t = to_loaded( here, to );
        const bool seen = dist <= range && f && t && here.sees( *f, *t, range );
        lua_pushboolean( s, seen ? 1 : 0 );
        return 1;
    } );
}

int ctx_cover( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        check_ctx( s, 1 );
        const tripoint_abs_ms from = check_position_arg( s, 2, "from" );
        const tripoint_abs_ms to = check_position_arg( s, 3, "to" );
        spend_map_budget( s, 1 );
        const map &here = get_map();
        const std::optional<tripoint_bub_ms> f = to_loaded( here, from );
        const std::optional<tripoint_bub_ms> t = to_loaded( here, to );
        int cover = 0;
        if( f && t && *f != *t ) {
            cover = here.obstacle_coverage( *f, *t );
        }
        lua_pushinteger( s, cover );
        return 1;
    } );
}

int talker_sees( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const Creature &c = check_creature( check_talker( s, 1 ), "sees()" );
        const Creature *target = nullptr;
        if( luaL_testudata( s, 2, mt_talker ) != nullptr ) {
            target = &check_creature( check_talker( s, 2 ), "sees()" );
        }
        const tripoint_abs_ms to = target != nullptr ? target->pos_abs() :
                                   check_position_arg( s, 2, "pos" );
        const std::int64_t dist = query_distance( c.pos_abs(), to );
        spend_map_budget( s, 1 + std::min<std::int64_t>( dist, max_query_radius ) );
        const map &here = get_map();
        const std::optional<tripoint_bub_ms> t = to_loaded( here, to );
        bool seen = false;
        // Creature::sees() does not check that the viewer is on the map.
        if( t && to_loaded( here, c.pos_abs() ) ) {
            if( target != nullptr ) {
                seen = c.sees( here, *target );
            } else {
                // The player sees through clairvoyance fields, as drawn on screen.
                // Character::sees() counts them for creatures but not for positions.
                seen = c.sees( here, *t ) || ( c.is_avatar() && field_fd_clairvoyant.is_valid() &&
                                               here.get_field( *t, field_fd_clairvoyant ) != nullptr );
            }
        }
        lua_pushboolean( s, seen ? 1 : 0 );
        return 1;
    } );
}

int talker_endangered_at( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const Creature &c = check_creature( check_talker( s, 1 ), "endangered_at()" );
        const std::optional<tripoint_bub_ms> p = loaded_tile( s, 2, "pos" );
        bool danger = false;
        if( p ) {
            const map &here = get_map();
            // A removed field stays on the tile, dead, until fields are next processed.
            for( const auto &entry : here.field_at( *p ) ) {
                danger = danger || ( entry.second.is_field_alive() && c.is_dangerous_field( entry.second ) );
            }
            const trap &tr = here.tr_at( *p );
            if( !danger && !tr.is_null() && !tr.is_benign() &&
                !here.veh_at( *p ).part_with_feature( "BOARDABLE", true ) ) {
                // Terrain such as lava or a pit is a trap in plain sight.  Others count only if
                // the character knows of them, so a script cannot give away a hidden trap.
                const Character *who = c.as_character();
                danger = here.ter( *p )->trap == tr.loadid ||
                         ( who != nullptr && tr.can_see( *p, *who ) );
            }
        }
        lua_pushboolean( s, danger ? 1 : 0 );
        return 1;
    } );
}

int ctx_creatures( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_ctx_ud *ud = check_ctx( s, 1 );
        const tripoint_abs_ms center = check_position_arg( s, 2, "pos" );
        const int radius = check_radius_arg( s, 3, "radius" );
        lua_runtime &rt = runtime_from_state( s );
        std::vector<Creature *> found;
        int examined = 0;
        for( Creature &c : g->all_creatures() ) {
            ++examined;
            if( !c.is_dead_state() && query_distance( c.pos_abs(), center ) <= radius ) {
                found.push_back( &c );
            }
        }
        spend_map_budget( s, examined + static_cast<int>( found.size() ) );
        // Nearest first; ties by position, then characters before the monsters they ride, so
        // the order never depends on the tracker's.
        const auto sort_key = [&center]( const Creature * c ) {
            const tripoint_abs_ms p = c->pos_abs();
            return std::make_tuple( query_distance( p, center ), p.z(), p.y(), p.x(),
                                    c->is_avatar() ? 0 : c->is_npc() ? 1 : 2 );
        };
        std::sort( found.begin(), found.end(), [&sort_key]( const Creature * a, const Creature * b ) {
            return sort_key( a ) < sort_key( b );
        } );
        const bool mutable_talkers = !ud->is_query && ud->mut_d != nullptr;
        lua_createtable( s, static_cast<int>( found.size() ), 0 );
        lua_Integer n = 0;
        for( Creature *c : found ) {
            talker *mut_t = nullptr;
            const_talker *const_t = nullptr;
            std::unique_ptr<const_talker> owner;
            if( mutable_talkers ) {
                std::unique_ptr<talker> t = get_talker_for( *c );
                mut_t = t.get();
                const_t = mut_t;
                owner = std::move( t );
            } else {
                owner = get_const_talker_for( *c );
                const_t = owner.get();
            }
            rt.scoped_talkers.push_back( scoped_talker{ ud->scope_id, std::move( owner ) } );
            push_talker_ud( s, ud->scope_id, mut_t, const_t, ud->is_query, rt.creature_generation );
            lua_rawseti( s, -2, ++n );
        }
        return 1;
    } );
}

int cata_register_handler( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string name = check_string_arg( s, 1, "name" );
        if( name.empty() ) {
            throw std::runtime_error( "handler name cannot be empty" );
        }
        if( lua_type( s, 2 ) != LUA_TFUNCTION ) {
            throw std::runtime_error( "expected function for handler '" + name + "'" );
        }
        register_named_value( s, reg_key_handlers, reg_key_handler_owners, "handler", name );
        return 0;
    } );
}

int cata_register_query( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string name = check_string_arg( s, 1, "name" );
        if( name.empty() ) {
            throw std::runtime_error( "query name cannot be empty" );
        }
        if( lua_type( s, 2 ) != LUA_TFUNCTION ) {
            throw std::runtime_error( "expected function for query '" + name + "'" );
        }
        register_named_value( s, reg_key_queries, reg_key_query_owners, "query", name );
        return 0;
    } );
}

int cata_register_service( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string name = check_string_arg( s, 1, "name" );
        if( name.empty() ) {
            throw std::runtime_error( "service name cannot be empty" );
        }
        if( lua_isnoneornil( s, 2 ) ) {
            throw std::runtime_error( "service value cannot be nil for '" + name + "'" );
        }
        register_named_value( s, reg_key_services, reg_key_service_owners, "service", name );
        return 0;
    } );
}

int cata_get_service( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string name = check_string_arg( s, 1, "name" );
        lua_getfield( s, LUA_REGISTRYINDEX, reg_key_services );
        lua_pushlstring( s, name.data(), name.size() );
        lua_rawget( s, -2 );
        lua_remove( s, -2 );
        return 1;
    } );
}

// cata.on_loaded(fn): queue fn to run once every mod's lua_scripts have loaded, in the
// order registered.  A script can use it to fetch services from mods that load after it.
int cata_on_loaded( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string mod_ident = check_string_arg( s, lua_upvalueindex( 1 ), "mod_ident" );
        if( lua_type( s, 1 ) != LUA_TFUNCTION ) {
            throw std::runtime_error( "expected function for cata.on_loaded()" );
        }
        if( !runtime_from_state( s ).loading_scripts ) {
            throw std::runtime_error( "cata.on_loaded() can only be called while mod scripts load" );
        }
        lua_getfield( s, LUA_REGISTRYINDEX, reg_key_on_loaded );
        lua_createtable( s, 0, 2 );
        lua_pushlstring( s, mod_ident.data(), mod_ident.size() );
        lua_setfield( s, -2, "mod" );
        lua_pushvalue( s, 1 );
        lua_setfield( s, -2, "fn" );
        lua_rawseti( s, -2, static_cast<lua_Integer>( lua_rawlen( s, -2 ) ) + 1 );
        lua_pop( s, 1 );
        return 0;
    } );
}

// Prefixes msg with the calling script's "file:line:", as luaL_error() does.
std::string with_script_position( lua_State *L, const std::string &msg )
{
    luaL_where( L, 1 );
    std::string where = lua_tostring( L, -1 );
    lua_pop( L, 1 );
    return where + msg;
}

// cata.on_event(name, fn): run fn(ctx, ev) for every event-bus event of that type, after the
// EVENT EoCs for it.  Only accepted while mod scripts load.
int cata_on_event( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string mod_ident = check_string_arg( s, lua_upvalueindex( 1 ), "mod_ident" );
        const std::string name = check_string_arg( s, 1, "event name" );
        if( lua_type( s, 2 ) != LUA_TFUNCTION ) {
            throw std::runtime_error( with_script_position( s,
                                      "expected function for cata.on_event('" + name + "')" ) );
        }
        lua_runtime &rt = runtime_from_state( s );
        if( !rt.loading_scripts ) {
            throw std::runtime_error( with_script_position( s,
                                      "cata.on_event() can only be called while mod scripts load" ) );
        }
        const std::optional<event_type> type = io::string_to_enum_optional<event_type>( name );
        if( !type || *type == event_type::num_event_types ) {
            throw std::runtime_error( with_script_position( s, "mod '" + mod_ident +
                                      "' registered a handler for unknown event type '" + name + "'" ) );
        }

        lua_getfield( s, LUA_REGISTRYINDEX, reg_key_event_handlers );
        lua_pushlstring( s, name.data(), name.size() );
        lua_rawget( s, -2 );
        if( !lua_istable( s, -1 ) ) {
            lua_pop( s, 1 );
            lua_newtable( s );
            lua_pushlstring( s, name.data(), name.size() );
            lua_pushvalue( s, -2 );
            lua_rawset( s, -4 );
        }
        lua_createtable( s, 0, 2 );
        lua_pushlstring( s, mod_ident.data(), mod_ident.size() );
        lua_setfield( s, -2, "mod" );
        lua_pushvalue( s, 2 );
        lua_setfield( s, -2, "fn" );
        lua_rawseti( s, -2, static_cast<lua_Integer>( lua_rawlen( s, -2 ) ) + 1 );
        lua_pop( s, 2 );

        const std::size_t idx = static_cast<std::size_t>( *type );
        if( rt.event_has_handlers.size() <= idx ) {
            rt.event_has_handlers.resize( static_cast<std::size_t>( event_type::num_event_types ), false );
        }
        rt.event_has_handlers[idx] = true;
        return 0;
    } );
}

// cata.turn(): turns elapsed since the start of the calendar, as an integer.
int cata_turn( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        lua_pushinteger( s, static_cast<lua_Integer>( to_turns<std::int64_t>( calendar::turn -
                         calendar::turn_zero ) ) );
        return 1;
    } );
}

// Whether the current world has this mod.
int cata_mod_is_loaded( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const mod_id mod( check_string_arg( s, 1, "mod_id" ) );
        bool found = false;
        if( world_generator && world_generator->active_world ) {
            const std::vector<mod_id> &mods = world_generator->active_world->active_mod_order;
            found = std::find( mods.begin(), mods.end(), mod ) != mods.end();
        }
        lua_pushboolean( s, found ? 1 : 0 );
        return 1;
    } );
}

struct described_object {
    std::string name;
    std::string description;
};

template<typename Id>
const auto &checked_obj( const std::string &kind, const std::string &id_str )
{
    const Id id( id_str );
    if( !id.is_valid() ) {
        throw std::runtime_error( "unknown " + kind + " id: " + id_str );
    }
    return id.obj();
}

// The object that cata.name_of() and cata.description_of() ask about, in the player's language.
described_object check_described_object( lua_State *L )
{
    const std::string kind = check_string_arg( L, 1, "kind" );
    const std::string id = check_string_arg( L, 2, "id" );
    if( kind == "trait" ) {
        const mutation_branch &obj = checked_obj<trait_id>( kind, id );
        return { obj.name(), obj.desc() };
    } else if( kind == "skill" ) {
        const Skill &obj = checked_obj<skill_id>( kind, id );
        return { obj.name(), obj.description() };
    } else if( kind == "spell" ) {
        const spell_type &obj = checked_obj<spell_id>( kind, id );
        return { obj.name.translated(), obj.description.translated() };
    } else if( kind == "proficiency" ) {
        const proficiency &obj = checked_obj<proficiency_id>( kind, id );
        return { obj.name(), obj.description() };
    } else if( kind == "recipe" ) {
        const recipe &obj = checked_obj<recipe_id>( kind, id );
        return { obj.result_name(), obj.description.translated() };
    }
    throw std::runtime_error( "unknown kind: " + kind );
}

int cata_name_of( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string name = check_described_object( s ).name;
        lua_pushlstring( s, name.data(), name.size() );
        return 1;
    } );
}

int cata_description_of( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string description = check_described_object( s ).description;
        lua_pushlstring( s, description.data(), description.size() );
        return 1;
    } );
}

int cata_log( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string msg = check_string_arg( s, 1, "message" );
        DebugLog( D_INFO, DC_ALL ) << "[lua] " << msg;
        return 0;
    } );
}

int cata_print( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const int n = lua_gettop( s );
        std::string line;
        for( int i = 1; i <= n; ++i ) {
            if( i > 1 ) {
                line.push_back( '\t' );
            }
            const int t = lua_type( s, i );
            switch( t ) {
                case LUA_TNIL:
                    line.append( "nil" );
                    break;
                case LUA_TBOOLEAN:
                    line.append( lua_toboolean( s, i ) ? "true" : "false" );
                    break;
                case LUA_TNUMBER:
                    line.append( std::to_string( static_cast<double>( lua_tonumber( s, i ) ) ) );
                    break;
                case LUA_TSTRING: {
                    std::size_t len = 0;
                    const char *part = lua_tolstring( s, i, &len );
                    if( part != nullptr ) {
                        line.append( part, len );
                    }
                    break;
                }
                default:
                    line.append( lua_typename( s, t ) );
                    break;
            }
        }
        DebugLog( D_INFO, DC_ALL ) << "[lua] " << line;
        return 0;
    } );
}

// _(text): the text in the player's language.
int lua_gettext( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string msgid = check_string_arg( s, 1, "text" );
        // gettext maps "" to the catalogue header.
        const std::string translated = msgid.empty() ? msgid : _( msgid );
        lua_pushlstring( s, translated.data(), translated.size() );
        return 1;
    } );
}

// n_gettext(singular, plural, count): the form for count in the player's language.
int lua_n_gettext( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        const std::string singular = check_string_arg( s, 1, "singular" );
        const std::string plural = check_string_arg( s, 2, "plural" );
        const int count = check_int_arg( s, 3, "count" );
        // Through int64: std::abs( INT_MIN ) overflows, and long is 32 bits on Windows.
        const std::int64_t wide = count;
        const unsigned long n = static_cast<unsigned long>( wide < 0 ? -wide : wide );
        // gettext maps "" to the catalogue header.
        const std::string translated = singular.empty() ? ( n == 1 ? singular : plural ) :
                                       n_gettext( singular.c_str(), plural.c_str(), n );
        lua_pushlstring( s, translated.data(), translated.size() );
        return 1;
    } );
}

int readonly_newindex( lua_State *L )
{
    return luaL_error( L, "attempted to modify read-only shared Lua table" );
}

bool is_safe_relative_module_name( std::string_view name )
{
    if( name.empty() || name.size() > 128 ) {
        return false;
    }
    if( name.front() == '/' || name.front() == '.' || name.back() == '/' || name.back() == '.' ) {
        return false;
    }
    if( name.find( ".." ) != std::string_view::npos ||
        name.find( "//" ) != std::string_view::npos ) {
        return false;
    }
    for( const char ch : name ) {
        // ASCII only: the locale's isalnum() accepts bytes above 0x7F on Windows.
        const bool ascii_alnum = ( ch >= 'a' && ch <= 'z' ) || ( ch >= 'A' && ch <= 'Z' ) ||
                                 ( ch >= '0' && ch <= '9' );
        if( !ascii_alnum && ch != '_' && ch != '-' && ch != '.' && ch != '/' ) {
            return false;
        }
    }
    return true;
}

bool is_path_within_root( const std::filesystem::path &root, const std::filesystem::path &target )
{
    std::error_code ec;
    const std::filesystem::path canon_root = std::filesystem::weakly_canonical( root, ec );
    if( ec ) {
        return false;
    }
    const std::filesystem::path canon_target = std::filesystem::weakly_canonical( target, ec );
    if( ec ) {
        return false;
    }
    auto root_it = canon_root.begin();
    auto target_it = canon_target.begin();
    for( ; root_it != canon_root.end(); ++root_it, ++target_it ) {
        if( target_it == canon_target.end() || *root_it != *target_it ) {
            return false;
        }
    }
    return true;
}

int mod_local_require( lua_State *L )
{
    return lua_cpp_trampoline( L, []( lua_State * s ) {
        // Upvalues: 1 = mod_ident (string), 2 = mod_env (table)
        const std::string mod_ident = check_string_arg( s, lua_upvalueindex( 1 ), "mod_ident" );
        const std::string req_name = check_string_arg( s, 1, "module" );
        if( !is_safe_relative_module_name( req_name ) ) {
            throw std::runtime_error( "invalid Lua module name '" + req_name + "'" );
        }

        // Check per-mod loaded cache.
        lua_getfield( s, LUA_REGISTRYINDEX, reg_key_mod_loaded );
        lua_pushlstring( s, mod_ident.data(), mod_ident.size() );
        lua_rawget( s, -2 );
        if( !lua_istable( s, -1 ) ) {
            lua_pop( s, 1 );
            lua_newtable( s );
            lua_pushlstring( s, mod_ident.data(), mod_ident.size() );
            lua_pushvalue( s, -2 );
            lua_rawset( s, -4 );
        }
        // Stack: ..., mod_loaded_root, this_mod_loaded
        lua_pushlstring( s, req_name.data(), req_name.size() );
        lua_rawget( s, -2 );
        if( !lua_isnil( s, -1 ) ) {
            if( lua_islightuserdata( s, -1 ) ) {
                throw std::runtime_error( "circular require() for module '" + req_name +
                                          "' in mod '" + mod_ident + "'" );
            }
            lua_remove( s, -2 );
            lua_remove( s, -2 );
            return 1;
        }
        lua_pop( s, 1 ); // pop nil

        lua_runtime &rt = runtime_from_state( s );
        auto root_it = rt.mod_lua_roots.find( mod_ident );
        if( root_it == rt.mod_lua_roots.end() ) {
            throw std::runtime_error( "mod '" + mod_ident + "' has no Lua root for require()" );
        }
        std::string rel_path = req_name;
        std::replace( rel_path.begin(), rel_path.end(), '.', '/' );
        rel_path += ".lua";

        const std::filesystem::path target = root_it->second / std::filesystem::u8path( rel_path );
        if( !is_path_within_root( root_it->second, target ) ) {
            throw std::runtime_error( "Lua require() path escapes mod lua directory: " + req_name );
        }
        if( !file_exist( target ) ) {
            throw std::runtime_error( "Lua module '" + req_name + "' not found in mod '" +
                                      mod_ident + "'" );
        }

        const std::string source = read_entire_file( target );
        const std::string chunk_name = "@" + mod_ident + "/lua/" + rel_path;

        // Mark in-progress sentinel to catch circular require().
        static int in_progress_sentinel = 0;
        lua_pushlstring( s, req_name.data(), req_name.size() );
        lua_pushlightuserdata( s, &in_progress_sentinel );
        lua_rawset( s, -3 );

        const int load_rc = luaL_loadbufferx( s, source.data(), source.size(),
                                              chunk_name.c_str(), "t" );
        if( load_rc != LUA_OK ) {
            const char *msg = lua_tostring( s, -1 );
            std::string err = msg ? msg : "failed to load Lua module";
            lua_pop( s, 1 );
            // Clear sentinel
            lua_pushlstring( s, req_name.data(), req_name.size() );
            lua_pushnil( s );
            lua_rawset( s, -3 );
            throw std::runtime_error( err );
        }

        // Bind chunk _ENV to the mod's isolated environment (upvalue 2).
        lua_pushvalue( s, lua_upvalueindex( 2 ) );
        lua_setupvalue( s, -2, 1 );

        const int call_rc = pcall_with_traceback( s, 0, 1 );
        if( call_rc != LUA_OK ) {
            const char *msg = lua_tostring( s, -1 );
            std::string err = msg ? msg : "runtime error in Lua module";
            lua_pop( s, 1 );
            lua_pushlstring( s, req_name.data(), req_name.size() );
            lua_pushnil( s );
            lua_rawset( s, -3 );
            throw std::runtime_error( err );
        }

        if( lua_isnil( s, -1 ) ) {
            lua_pop( s, 1 );
            lua_pushboolean( s, 1 );
        }
        // Cache result: this_mod_loaded[req_name] = result
        lua_pushlstring( s, req_name.data(), req_name.size() );
        lua_pushvalue( s, -2 );
        lua_rawset( s, -4 );

        // Stack: ..., mod_loaded_root, this_mod_loaded, result
        lua_remove( s, -2 );
        lua_remove( s, -2 );
        return 1;
    } );
}

void push_readonly_proxy( lua_State *L, int target_idx )
{
    const int abs_target = lua_absindex( L, target_idx );
    lua_newtable( L ); // proxy
    lua_newtable( L ); // mt
    lua_pushvalue( L, abs_target );
    lua_setfield( L, -2, "__index" );
    lua_pushcfunction( L, readonly_newindex );
    lua_setfield( L, -2, "__newindex" );
    lua_pushboolean( L, 0 );
    lua_setfield( L, -2, "__metatable" );
    lua_setmetatable( L, -2 );
}

void register_metatables( lua_State *L )
{
    static const luaL_Reg ctx_methods[] = {
        { "is_query", ctx_is_query },
        { "has_alpha", ctx_has_alpha },
        { "has_beta", ctx_has_beta },
        { "u", ctx_u },
        { "npc", ctx_npc },
        { "get_context", ctx_get_context },
        { "set_context", ctx_set_context },
        { "get_global", ctx_get_global },
        { "set_global", ctx_set_global },
        { "test_eoc", ctx_test_eoc },
        { "run_eoc", ctx_run_eoc },
        { "queue_eoc", ctx_queue_eoc },
        { "rng_int", ctx_rng_int },
        { "rng_float", ctx_rng_float },
        { "x_in_y", ctx_x_in_y },
        { "one_in", ctx_one_in },
        { "add_msg", ctx_add_msg },
        { "menu", ctx_menu },
        { "ter", ctx_ter },
        { "furn", ctx_furn },
        { "fields", ctx_fields },
        { "has_flag", ctx_has_flag },
        { "move_cost", ctx_move_cost },
        { "passable", ctx_passable },
        { "has_floor", ctx_has_floor },
        { "distance", ctx_distance },
        { "sees", ctx_sees },
        { "cover", ctx_cover },
        { "creatures", ctx_creatures },
        { nullptr, nullptr }
    };

    luaL_newmetatable( L, mt_context );
    lua_newtable( L );
    luaL_setfuncs( L, ctx_methods, 0 );
    lua_setfield( L, -2, "__index" );
    lua_pushboolean( L, 0 );
    lua_setfield( L, -2, "__metatable" );
    lua_pop( L, 1 );

    static const luaL_Reg talker_methods[] = {
        { "get_var", talker_get_var },
        { "set_var", talker_set_var },
        { "has_trait", talker_has_trait },
        { "has_flag", talker_has_flag },
        { "has_effect", talker_has_effect },
        { "effect_intensity", talker_effect_intensity },
        { "vitamin", talker_vitamin },
        { "has_bionic", talker_has_bionic },
        { "skill", talker_skill },
        { "spell_level", talker_spell_level },
        { "power_j", talker_power_j },
        { "pain", talker_pain },
        { "stat", talker_stat },
        { "highest_spell_level", talker_highest_spell_level },
        { "spell_level_sum", talker_spell_level_sum },
        { "has_proficiency", talker_has_proficiency },
        { "knows_recipe", talker_knows_recipe },
        { "id", talker_id },
        { "pos", talker_pos },
        { "kind", talker_kind },
        { "monster_type", talker_monster_type },
        { "is_hallucination", talker_is_hallucination },
        { "hp_fraction", talker_hp_fraction },
        { "attitude_to", talker_attitude_to },
        { "sees", talker_sees },
        { "endangered_at", talker_endangered_at },
        { nullptr, nullptr }
    };

    luaL_newmetatable( L, mt_talker );
    lua_newtable( L );
    luaL_setfuncs( L, talker_methods, 0 );
    lua_setfield( L, -2, "__index" );
    lua_pushboolean( L, 0 );
    lua_setfield( L, -2, "__metatable" );
    lua_pop( L, 1 );
}

void ensure_initialized()
{
    lua_runtime &rt = get_runtime();
    if( rt.L != nullptr ) {
        return;
    }

    rt.mem.used = 0;
    lua_State *L = lua_newstate( tracked_lua_alloc, &rt.mem );
    if( L == nullptr ) {
        cata_fatal( "Failed to allocate embedded Lua 5.4 state" );
    }
    rt.L = L;
    lua_atpanic( L, lua_panic_handler );

    // Store runtime pointer and internal tables in Lua registry.
    lua_pushlightuserdata( L, &rt );
    lua_setfield( L, LUA_REGISTRYINDEX, reg_key_runtime );

    lua_newtable( L );
    lua_setfield( L, LUA_REGISTRYINDEX, reg_key_handlers );
    lua_newtable( L );
    lua_setfield( L, LUA_REGISTRYINDEX, reg_key_queries );
    lua_newtable( L );
    lua_setfield( L, LUA_REGISTRYINDEX, reg_key_services );
    lua_newtable( L );
    lua_setfield( L, LUA_REGISTRYINDEX, reg_key_mod_envs );
    lua_newtable( L );
    lua_setfield( L, LUA_REGISTRYINDEX, reg_key_mod_loaded );
    for( const char *owner_key : {
             reg_key_handler_owners, reg_key_query_owners, reg_key_service_owners,
             reg_key_on_loaded, reg_key_event_handlers, reg_key_stores
         } ) {
        lua_newtable( L );
        lua_setfield( L, LUA_REGISTRYINDEX, owner_key );
    }

    // Open restricted stdlib: base, table, string, utf8, math.
    // Explicitly omit io, os, debug, package, coroutine.
    luaL_requiref( L, LUA_GNAME, luaopen_base, 1 );
    lua_pop( L, 1 );
    luaL_requiref( L, LUA_TABLIBNAME, luaopen_table, 1 );
    lua_pop( L, 1 );
    luaL_requiref( L, LUA_STRLIBNAME, luaopen_string, 1 );
    lua_pop( L, 1 );
    luaL_requiref( L, LUA_UTF8LIBNAME, luaopen_utf8, 1 );
    lua_pop( L, 1 );
    luaL_requiref( L, LUA_MATHLIBNAME, luaopen_math, 1 );
    lua_pop( L, 1 );

    // Strip unsafe or non-deterministic globals.
    lua_pushglobaltable( L );
    for( const char *blocked : {
             "dofile", "loadfile", "load", "collectgarbage"
         } ) {
        lua_pushnil( L );
        lua_setfield( L, -2, blocked );
    }
    lua_pushcfunction( L, cata_print );
    lua_setfield( L, -2, "print" );
    // Translation lookups, spelled as in C++ so lang/update_pot.sh extracts their literals.
    lua_pushcfunction( L, lua_gettext );
    lua_setfield( L, -2, "_" );
    lua_pushcfunction( L, lua_n_gettext );
    lua_setfield( L, -2, "n_gettext" );

    // Strip math.random / math.randomseed so gameplay randomness goes via ctx:rng_*.
    lua_getfield( L, -1, "math" );
    if( lua_istable( L, -1 ) ) {
        lua_pushnil( L );
        lua_setfield( L, -2, "random" );
        lua_pushnil( L );
        lua_setfield( L, -2, "randomseed" );
    }
    lua_pop( L, 1 ); // pop math

    // Strings share one metatable whose __index is the real `string` table.  Hide it so a
    // mod cannot reach that table through getmetatable("") and change it for every mod.
    lua_pushliteral( L, "" );
    if( lua_getmetatable( L, -1 ) != 0 ) {
        lua_pushboolean( L, 0 );
        lua_setfield( L, -2, "__metatable" );
        lua_pop( L, 1 ); // pop string metatable
    }
    lua_pop( L, 1 ); // pop ""

    // `cata` is built per mod in push_mod_env(), so registration knows the calling mod.
    // Build read-only shared globals table backing every mod's _ENV.
    lua_newtable( L ); // shared_raw
    lua_pushnil( L );
    while( lua_next( L, -3 ) != 0 ) {
        // Copy everything except _G itself (each mod's _ENV has its own _G) and the library
        // tables, which each mod receives copies of.  Leaving the originals out means a mod
        // that sets `string = nil` cannot fall through to the real, shared `string` table.
        if( lua_type( L, -2 ) == LUA_TSTRING ) {
            const std::string_view key = lua_tostring( L, -2 );
            const bool per_mod = std::any_of( per_mod_library_tables.begin(),
            per_mod_library_tables.end(), [key]( const char *lib ) {
                return key == lib;
            } );
            if( key == "_G" || per_mod ) {
                lua_pop( L, 1 );
                continue;
            }
        }
        lua_pushvalue( L, -2 );
        lua_insert( L, -2 );
        lua_rawset( L, -4 );
    }
    push_readonly_proxy( L, -1 );
    lua_remove( L, -2 ); // pop shared_raw
    lua_setfield( L, LUA_REGISTRYINDEX, reg_key_shared_globals );
    lua_pop( L, 1 ); // pop global table

    register_metatables( L );
}

// Pushes the mod's isolated _ENV table onto the stack (creating it if needed).
void push_mod_env( lua_State *L, const std::string &mod_ident )
{
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_mod_envs );
    lua_pushlstring( L, mod_ident.data(), mod_ident.size() );
    lua_rawget( L, -2 );
    if( lua_istable( L, -1 ) ) {
        lua_remove( L, -2 );
        return;
    }
    lua_pop( L, 1 ); // pop nil

    lua_newtable( L ); // mod_env
    // mod_env._G = mod_env
    lua_pushvalue( L, -1 );
    lua_setfield( L, -2, "_G" );

    // mod_env.require = closure(mod_ident, mod_env)
    lua_pushlstring( L, mod_ident.data(), mod_ident.size() );
    lua_pushvalue( L, -2 );
    lua_pushcclosure( L, mod_local_require, 2 );
    lua_setfield( L, -2, "require" );

    // Own shallow copies of the library tables: a mod that writes to `string` or `math`
    // (directly or with rawset) changes only its own copy.
    lua_pushglobaltable( L );
    for( const char *lib : per_mod_library_tables ) {
        lua_getfield( L, -1, lib );
        if( !lua_istable( L, -1 ) ) {
            lua_pop( L, 1 );
            continue;
        }
        lua_newtable( L );
        lua_pushnil( L );
        while( lua_next( L, -3 ) != 0 ) {
            lua_pushvalue( L, -2 );
            lua_insert( L, -2 );
            lua_rawset( L, -4 );
        }
        lua_setfield( L, -4, lib ); // mod_env[lib] = copy
        lua_pop( L, 1 ); // pop original library table
    }
    lua_pop( L, 1 ); // pop global table

    // Per-mod read-only `cata` table.  Each function carries the mod ident as upvalue 1, and
    // a rawset on the proxy only reaches this mod's own proxy.
    static const luaL_Reg cata_funcs[] = {
        { "register_handler", cata_register_handler },
        { "register_query", cata_register_query },
        { "register_service", cata_register_service },
        { "get_service", cata_get_service },
        { "on_loaded", cata_on_loaded },
        { "on_event", cata_on_event },
        { "turn", cata_turn },
        { "log", cata_log },
        { "mod_is_loaded", cata_mod_is_loaded },
        { "name_of", cata_name_of },
        { "description_of", cata_description_of },
        { nullptr, nullptr }
    };
    lua_newtable( L );
    lua_pushlstring( L, mod_ident.data(), mod_ident.size() );
    luaL_setfuncs( L, cata_funcs, 1 );
    // cata.store: this mod's saved state.  The field itself is read-only, the table is not,
    // and a save load refills the same table, so scripts may keep a reference to it.
    lua_newtable( L );
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_stores );
    lua_pushlstring( L, mod_ident.data(), mod_ident.size() );
    lua_pushvalue( L, -3 );
    lua_rawset( L, -3 );
    lua_pop( L, 1 ); // pop stores registry
    lua_setfield( L, -2, "store" );
    push_readonly_proxy( L, -1 );
    lua_remove( L, -2 );
    lua_setfield( L, -2, "cata" );

    // Metatable: __index = shared_globals.  __metatable hides it, so the shared globals
    // proxy cannot be fetched with getmetatable(_ENV) and written with rawset.
    lua_newtable( L );
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_shared_globals );
    lua_setfield( L, -2, "__index" );
    lua_pushboolean( L, 0 );
    lua_setfield( L, -2, "__metatable" );
    lua_setmetatable( L, -2 );

    // Store in registry[reg_key_mod_envs][mod_ident]
    lua_pushlstring( L, mod_ident.data(), mod_ident.size() );
    lua_pushvalue( L, -2 );
    lua_rawset( L, -4 );

    lua_remove( L, -2 ); // pop mod_envs table
}

bool execute_chunk_in_mod( const std::string &mod_ident, const std::string &chunk_name,
                           const std::string &code, std::string *error_out )
{
    ensure_initialized();
    lua_runtime &rt = get_runtime();
    lua_State *L = rt.L;

    depth_guard dg( chunk_name.c_str() );
    if( !dg.ok() ) {
        if( error_out != nullptr ) {
            *error_out = "EoC/Lua maximum recursion depth exceeded";
        }
        return false;
    }

    const int top = lua_gettop( L );
    on_out_of_scope restore_stack( [L, top]() {
        lua_settop( L, top );
    } );

    const int load_rc = luaL_loadbufferx( L, code.data(), code.size(), chunk_name.c_str(), "t" );
    if( load_rc != LUA_OK ) {
        const char *msg = lua_tostring( L, -1 );
        const std::string err = msg ? msg : "failed to compile Lua chunk";
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "Lua load error in %s: %s", chunk_name, err );
        }
        return false;
    }

    push_mod_env( L, mod_ident );
    lua_setupvalue( L, -2, 1 );

    lua_call_scope_guard scope( rt );
    const int call_rc = pcall_with_traceback( L, 0, 0 );
    if( call_rc != LUA_OK ) {
        const char *msg = lua_tostring( L, -1 );
        const std::string err = msg ? msg : "Lua runtime error";
        if( call_rc == LUA_ERRMEM ) {
            lua_settop( L, top );
            lua_gc( L, LUA_GCCOLLECT, 0 );
        }
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "Lua execution error in %s: %s", chunk_name, err );
        }
        return false;
    }
    return true;
}

bool is_safe_mod_script_relpath( std::string_view rel )
{
    if( rel.empty() || rel.front() == '/' || rel.front() == '\\' ) {
        return false;
    }
    if( rel.find( ".." ) != std::string_view::npos ||
        rel.find( ':' ) != std::string_view::npos ) {
        return false;
    }
    return true;
}

// Runs and clears the callbacks queued by cata.on_loaded().  The first error goes to
// error_out when given; otherwise each error raises a debugmsg.
bool finish_script_load( std::string *error_out )
{
    lua_runtime &rt = get_runtime();
    rt.loading_scripts = false;
    if( rt.L == nullptr ) {
        return true;
    }
    lua_State *L = rt.L;
    const int top = lua_gettop( L );
    on_out_of_scope restore_stack( [L, top]() {
        lua_settop( L, top );
    } );

    // Swap in an empty queue first, so the callbacks run exactly once.
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_on_loaded );
    const int queue_idx = lua_gettop( L );
    lua_newtable( L );
    lua_setfield( L, LUA_REGISTRYINDEX, reg_key_on_loaded );

    bool all_ok = true;
    const lua_Integer count = static_cast<lua_Integer>( lua_rawlen( L, queue_idx ) );
    for( lua_Integer i = 1; i <= count; ++i ) {
        lua_rawgeti( L, queue_idx, i );
        lua_getfield( L, -1, "mod" );
        const std::string mod_ident = lua_tostring( L, -1 );
        lua_pop( L, 1 );
        lua_getfield( L, -1, "fn" );
        lua_remove( L, -2 ); // pop entry

        lua_call_scope_guard scope( rt );
        const int rc = pcall_with_traceback( L, 0, 0 );
        if( rc != LUA_OK ) {
            const char *msg = lua_tostring( L, -1 );
            const std::string err = "Lua on_loaded callback from mod '" + mod_ident + "' failed: " +
                                    ( msg ? msg : "Lua runtime error" );
            lua_pop( L, 1 );
            if( rc == LUA_ERRMEM ) {
                lua_gc( L, LUA_GCCOLLECT, 0 );
            }
            if( error_out != nullptr ) {
                if( all_ok ) {
                    *error_out = err;
                }
            } else {
                debugmsg( "%s", err );
            }
            all_ok = false;
        }
    }
    return all_ok;
}

// Pushes an event field: integers and character ids as integers, a tripoint as a table
// { x, y, z }, anything else as its string form.
void push_event_field( lua_State *L, const cata_variant &v )
{
    const cata_variant_type type = v.type();
    if( type == cata_variant_type::int_ ) {
        lua_pushinteger( L, v.get<cata_variant_type::int_>() );
    } else if( type == cata_variant_type::bool_ ) {
        lua_pushboolean( L, v.get<cata_variant_type::bool_>() ? 1 : 0 );
    } else if( type == cata_variant_type::character_id ) {
        lua_pushinteger( L, v.get<cata_variant_type::character_id>().get_value() );
    } else if( type == cata_variant_type::tripoint ) {
        const tripoint p = v.get<cata_variant_type::tripoint>();
        lua_createtable( L, 0, 3 );
        lua_pushinteger( L, p.x );
        lua_setfield( L, -2, "x" );
        lua_pushinteger( L, p.y );
        lua_setfield( L, -2, "y" );
        lua_pushinteger( L, p.z );
        lua_setfield( L, -2, "z" );
    } else {
        const std::string str = v.get_string();
        lua_pushlstring( L, str.data(), str.size() );
    }
}

// Runs every enabled cata.on_event() handler for e, in registration order.  A handler that
// raises an error is reported once and disabled.
void dispatch_event( lua_runtime &rt, const cata::event &e, std::unique_ptr<talker> alpha,
                     std::unique_ptr<talker> beta )
{
    const std::string name = io::enum_to_string( e.type() );
    depth_guard dg( name.c_str() );
    if( !dg.ok() ) {
        return;
    }
    lua_State *L = rt.L;
    const int top = lua_gettop( L );
    on_out_of_scope restore_stack( [L, top]() {
        lua_settop( L, top );
    } );

    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_event_handlers );
    lua_pushlstring( L, name.data(), name.size() );
    lua_rawget( L, -2 );
    if( !lua_istable( L, -1 ) ) {
        return;
    }
    const int list_idx = lua_gettop( L );

    // The same read-only ev table goes to every handler.
    lua_createtable( L, 0, static_cast<int>( e.data().size() ) );
    for( const auto &field : e.data() ) {
        push_event_field( L, field.second );
        lua_setfield( L, -2, field.first.c_str() );
    }
    push_readonly_proxy( L, -1 );
    const int ev_idx = lua_gettop( L );

    global_variables::impl_t context;
    for( const auto &field : e.data() ) {
        context[field.first] = diag_value{ field.second };
    }
    dialogue d( std::move( alpha ), std::move( beta ), {}, context );

    ++rt.event_dispatch_depth;
    on_out_of_scope leave_dispatch( [&rt]() {
        --rt.event_dispatch_depth;
    } );
    bool any_enabled = false;
    const lua_Integer count = static_cast<lua_Integer>( lua_rawlen( L, list_idx ) );
    for( lua_Integer i = 1; i <= count; ++i ) {
        lua_rawgeti( L, list_idx, i );
        const int entry_idx = lua_gettop( L );
        lua_getfield( L, entry_idx, "disabled" );
        const bool disabled = lua_toboolean( L, -1 ) != 0;
        lua_pop( L, 1 );
        if( disabled ) {
            lua_pop( L, 1 );
            continue;
        }
        lua_getfield( L, entry_idx, "fn" );
        lua_call_scope_guard scope( rt );
        push_context_ud( L, scope.scope_id, &d, &d, false );
        lua_pushvalue( L, ev_idx );
        const int rc = pcall_with_traceback( L, 2, 0 );
        if( rc == LUA_OK ) {
            any_enabled = true;
        } else {
            const char *msg = lua_tostring( L, -1 );
            const std::string err = msg ? msg : "Lua runtime error";
            lua_pop( L, 1 );
            if( rc == LUA_ERRMEM ) {
                lua_gc( L, LUA_GCCOLLECT, 0 );
            }
            lua_getfield( L, entry_idx, "mod" );
            const std::string mod_ident = lua_tostring( L, -1 ) ? lua_tostring( L, -1 ) : "";
            lua_pop( L, 1 );
            lua_pushboolean( L, 1 );
            lua_setfield( L, entry_idx, "disabled" );
            debugmsg( "Lua handler for event '%s' from mod '%s' failed and is now disabled: %s",
                      name, mod_ident, err );
        }
        lua_settop( L, entry_idx - 1 );
    }
    if( !any_enabled ) {
        // Every handler for this type has been disabled: skip the type from now on.
        rt.event_has_handlers[static_cast<std::size_t>( e.type() )] = false;
    }
}

bool is_valid_utf8( std::string_view text )
{
    std::size_t i = 0;
    while( i < text.size() ) {
        const unsigned char c = static_cast<unsigned char>( text[i] );
        int extra = 0;
        if( c < 0x80 ) {
            extra = 0;
        } else if( ( c & 0xE0 ) == 0xC0 && c >= 0xC2 ) {
            extra = 1;
        } else if( ( c & 0xF0 ) == 0xE0 ) {
            extra = 2;
        } else if( ( c & 0xF8 ) == 0xF0 && c <= 0xF4 ) {
            extra = 3;
        } else {
            return false;
        }
        if( text.size() - i <= static_cast<std::size_t>( extra ) ) {
            return false;
        }
        for( int k = 1; k <= extra; ++k ) {
            if( ( static_cast<unsigned char>( text[i + k] ) & 0xC0 ) != 0x80 ) {
                return false;
            }
        }
        i += extra + 1;
    }
    return true;
}

// Writes the Lua value at idx as JSON.  Throws std::runtime_error naming `path` for a value
// that cannot be saved.
void write_lua_value_json( lua_State *L, int idx, JsonOut &out, const std::string &path,
                           int depth, std::set<const void *> &visiting )
{
    idx = lua_absindex( L, idx );
    switch( lua_type( L, idx ) ) {
        case LUA_TBOOLEAN:
            out.write( lua_toboolean( L, idx ) != 0 );
            return;
        case LUA_TNUMBER:
            if( lua_isinteger( L, idx ) ) {
                out.write( static_cast<std::int64_t>( lua_tointeger( L, idx ) ) );
            } else {
                const double d = static_cast<double>( lua_tonumber( L, idx ) );
                if( !std::isfinite( d ) ) {
                    throw std::runtime_error( path + " is not a finite number" );
                }
                out.write( d );
            }
            return;
        case LUA_TSTRING: {
            std::size_t len = 0;
            const char *str = lua_tolstring( L, idx, &len );
            const std::string_view text( str, len );
            if( !is_valid_utf8( text ) ) {
                throw std::runtime_error( path + " is not valid UTF-8 text" );
            }
            out.write( text );
            return;
        }
        case LUA_TTABLE:
            break;
        default:
            throw std::runtime_error( path + " is a " + luaL_typename( L, idx ) +
                                      ", which cannot be saved" );
    }

    if( depth >= max_saved_state_depth ) {
        throw std::runtime_error( path + " nests tables more than " +
                                  std::to_string( max_saved_state_depth ) + " deep" );
    }
    if( !lua_checkstack( L, 4 ) ) {
        throw std::runtime_error( path + " exhausted the Lua stack" );
    }
    const void *table_ptr = lua_topointer( L, idx );
    if( !visiting.insert( table_ptr ).second ) {
        throw std::runtime_error( path + " contains itself" );
    }

    // Sort out the keys: all strings make an object, exactly 1..n make an array.
    std::vector<std::string> string_keys;
    lua_Integer max_index = 0;
    std::size_t integer_keys = 0;
    bool other_keys = false;
    lua_pushnil( L );
    while( lua_next( L, idx ) != 0 ) {
        lua_pop( L, 1 ); // value
        if( lua_type( L, -1 ) == LUA_TSTRING ) {
            std::size_t len = 0;
            const char *key = lua_tolstring( L, -1, &len );
            string_keys.emplace_back( key, len );
        } else if( lua_isinteger( L, -1 ) && lua_tointeger( L, -1 ) >= 1 ) {
            ++integer_keys;
            max_index = std::max( max_index, lua_tointeger( L, -1 ) );
        } else {
            other_keys = true;
        }
    }
    if( other_keys || ( !string_keys.empty() && integer_keys > 0 ) ) {
        throw std::runtime_error( path + " mixes key types; a saved table needs either "
                                  "string keys or the keys 1 to n" );
    }
    if( integer_keys > 0 ) {
        if( max_index != static_cast<lua_Integer>( integer_keys ) ) {
            throw std::runtime_error( path + " is a list with gaps" );
        }
        out.start_array();
        for( lua_Integer i = 1; i <= max_index; ++i ) {
            lua_rawgeti( L, idx, i );
            write_lua_value_json( L, -1, out, path + "[" + std::to_string( i ) + "]", depth + 1,
                                  visiting );
            lua_pop( L, 1 );
        }
        out.end_array();
    } else {
        std::sort( string_keys.begin(), string_keys.end() );
        out.start_object();
        for( const std::string &key : string_keys ) {
            if( !is_valid_utf8( key ) ) {
                throw std::runtime_error( path + " has a key that is not valid UTF-8 text" );
            }
            lua_pushlstring( L, key.data(), key.size() );
            lua_rawget( L, idx );
            out.member( key );
            write_lua_value_json( L, -1, out, path + "." + key, depth + 1, visiting );
            lua_pop( L, 1 );
        }
        out.end_object();
    }
    visiting.erase( table_ptr );
}

// Pushes a saved JSON value as a Lua value.  A number with no fractional part becomes an
// integer.
void push_json_as_lua( lua_State *L, const JsonValue &jv, int depth )
{
    if( depth > max_saved_state_depth ) {
        jv.throw_error( "Lua saved state nests too deeply" );
    }
    luaL_checkstack( L, 4, "loading Lua saved state" );
    if( jv.test_object() ) {
        JsonObject obj = jv.get_object();
        obj.allow_omitted_members();
        lua_newtable( L );
        for( const JsonMember jm : obj ) {
            const std::string name = jm.name();
            lua_pushlstring( L, name.data(), name.size() );
            push_json_as_lua( L, jm, depth + 1 );
            lua_rawset( L, -3 );
        }
    } else if( jv.test_array() ) {
        lua_newtable( L );
        lua_Integer i = 0;
        for( const JsonValue elem : jv.get_array() ) {
            push_json_as_lua( L, elem, depth + 1 );
            lua_rawseti( L, -2, ++i );
        }
    } else if( jv.test_string() ) {
        const std::string str = jv.get_string();
        lua_pushlstring( L, str.data(), str.size() );
    } else if( jv.test_bool() ) {
        lua_pushboolean( L, jv.get_bool() ? 1 : 0 );
    } else if( jv.test_number() ) {
        if( json_number_is_integral( jv ) ) {
            lua_pushinteger( L, static_cast<lua_Integer>( jv.get_int64() ) );
        } else {
            lua_pushnumber( L, static_cast<lua_Number>( jv.get_float() ) );
        }
    } else {
        jv.throw_error( "Lua saved state holds an unsupported JSON value" );
    }
}

// Empties the table at idx in place.
void clear_table( lua_State *L, int idx )
{
    idx = lua_absindex( L, idx );
    for( ;; ) {
        lua_pushnil( L );
        if( lua_next( L, idx ) == 0 ) {
            return;
        }
        lua_pop( L, 1 ); // value
        lua_pushnil( L );
        lua_rawset( L, idx );
    }
}

} // namespace

void serialize_state( JsonOut &jsout )
{
    lua_runtime &rt = get_runtime();
    if( rt.L != nullptr ) {
        lua_State *L = rt.L;
        const int top = lua_gettop( L );
        on_out_of_scope restore_stack( [L, top]() {
            lua_settop( L, top );
        } );
        lua_getfield( L, LUA_REGISTRYINDEX, reg_key_stores );
        const int stores_idx = lua_gettop( L );
        lua_pushnil( L );
        while( lua_next( L, stores_idx ) != 0 ) {
            const std::string mod_ident = lua_tostring( L, -2 );
            const bool empty = [L]() {
                lua_pushnil( L );
                if( lua_next( L, -2 ) == 0 ) {
                    return true;
                }
                lua_pop( L, 2 );
                return false;
            }
            ();
            if( empty ) {
                // An unreadable state stays until the mod stores something new.
                if( unreadable_states().count( mod_ident ) == 0 ) {
                    saved_state_texts().erase( mod_ident );
                }
            } else {
                std::ostringstream os;
                JsonOut out( os );
                set_full_precision( os );
                std::set<const void *> visiting;
                try {
                    write_lua_value_json( L, -1, out, "cata.store", 0, visiting );
                    saved_state_texts()[mod_ident] = os.str();
                    unreadable_states().erase( mod_ident );
                } catch( const std::exception &ex ) {
                    lua_settop( L, stores_idx + 2 );
                    debugmsg( "Lua state of mod '%s' was not saved: %s.  %s", mod_ident, ex.what(),
                              saved_state_texts().count( mod_ident ) != 0 ?
                              "Its last saved state is written instead." : "Nothing is written for it." );
                }
            }
            lua_settop( L, stores_idx + 1 ); // keep the key for lua_next()
        }
    }
    write_saved_state_member( jsout );
}

void unserialize_state( const JsonObject &data )
{
    clear_saved_state();
    lua_runtime &rt = get_runtime();
    lua_State *L = rt.L;
    const int top = L != nullptr ? lua_gettop( L ) : 0;
    on_out_of_scope restore_stack( [L, top]() {
        if( L != nullptr ) {
            lua_settop( L, top );
        }
    } );
    int stores_idx = 0;
    if( L != nullptr ) {
        // Every store starts empty, so a save without state for a mod leaves it empty.
        lua_getfield( L, LUA_REGISTRYINDEX, reg_key_stores );
        stores_idx = lua_gettop( L );
        lua_pushnil( L );
        while( lua_next( L, stores_idx ) != 0 ) {
            clear_table( L, -1 );
            lua_pop( L, 1 );
        }
    }
    if( !data.has_member( "lua_state" ) ) {
        return;
    }
    JsonObject state = data.get_object( "lua_state" );
    state.allow_omitted_members();
    for( const JsonMember jm : state ) {
        const std::string mod_ident = jm.name();
        try {
            saved_state_texts()[mod_ident] = json_value_text( jm );
        } catch( const JsonError &err ) {
            debugmsg( "Lua state of mod '%s' could not be read: %s", mod_ident, err.what() );
            continue;
        }
        if( L == nullptr ) {
            continue;
        }
        lua_pushlstring( L, mod_ident.data(), mod_ident.size() );
        lua_rawget( L, stores_idx );
        if( !lua_istable( L, -1 ) ) {
            // Not loaded: its text is kept and written back.
            lua_pop( L, 1 );
            continue;
        }
        const int store_idx = lua_gettop( L );
        try {
            push_json_as_lua( L, jm, 0 );
            if( !lua_istable( L, -1 ) ) {
                jm.throw_error( "Lua saved state must be an object or a list" );
            }
            lua_pushnil( L );
            while( lua_next( L, -2 ) != 0 ) {
                lua_pushvalue( L, -2 );
                lua_insert( L, -2 );
                lua_rawset( L, store_idx );
            }
        } catch( const JsonError &err ) {
            clear_table( L, store_idx );
            unreadable_states().insert( mod_ident );
            debugmsg( "Lua state of mod '%s' could not be loaded and is kept unchanged: %s",
                      mod_ident, err.what() );
        }
        lua_settop( L, store_idx - 1 );
    }
}

void event_forwarder::notify( const cata::event &e )
{
    notify( e, nullptr, nullptr );
}

void event_forwarder::notify( const cata::event &e, std::unique_ptr<talker> alpha,
                              std::unique_ptr<talker> beta )
{
    if( !has_event_handler( e.type() ) ) {
        return;
    }
    if( !alpha ) {
        alpha = pick_event_alpha( e );
        if( !alpha ) {
            return;
        }
    }
    dispatch_event( get_runtime(), e, std::move( alpha ), std::move( beta ) );
}

bool has_event_handler( event_type type )
{
    const lua_runtime &rt = get_runtime();
    const std::size_t idx = static_cast<std::size_t>( type );
    return rt.L != nullptr && idx < rt.event_has_handlers.size() && rt.event_has_handlers[idx];
}

void remove_event_handlers_for_test( const std::string &mod_ident )
{
    lua_runtime &rt = get_runtime();
    if( rt.L == nullptr ) {
        return;
    }
    lua_State *L = rt.L;
    const int top = lua_gettop( L );
    on_out_of_scope restore_stack( [L, top]() {
        lua_settop( L, top );
    } );
    rt.event_has_handlers.assign( static_cast<std::size_t>( event_type::num_event_types ), false );
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_event_handlers );
    const int handlers_idx = lua_gettop( L );
    lua_pushnil( L );
    while( lua_next( L, handlers_idx ) != 0 ) {
        // key at -2 (event name), list at -1
        const int list_idx = lua_gettop( L );
        lua_newtable( L );
        const int kept_idx = lua_gettop( L );
        bool any_enabled = false;
        const lua_Integer count = static_cast<lua_Integer>( lua_rawlen( L, list_idx ) );
        for( lua_Integer i = 1; i <= count; ++i ) {
            lua_rawgeti( L, list_idx, i );
            lua_getfield( L, -1, "mod" );
            const bool same_mod = lua_tostring( L, -1 ) != nullptr && mod_ident == lua_tostring( L, -1 );
            lua_pop( L, 1 );
            lua_getfield( L, -1, "disabled" );
            const bool disabled = lua_toboolean( L, -1 ) != 0;
            lua_pop( L, 1 );
            if( same_mod ) {
                lua_pop( L, 1 );
                continue;
            }
            any_enabled = any_enabled || !disabled;
            lua_rawseti( L, kept_idx, static_cast<lua_Integer>( lua_rawlen( L, kept_idx ) ) + 1 );
        }
        // Replacing the value of an existing key is allowed during lua_next().
        lua_pushvalue( L, list_idx - 1 );
        lua_pushvalue( L, kept_idx );
        lua_rawset( L, handlers_idx );
        if( any_enabled ) {
            const std::optional<event_type> type =
                io::string_to_enum_optional<event_type>( lua_tostring( L, list_idx - 1 ) );
            if( type ) {
                rt.event_has_handlers[static_cast<std::size_t>( *type )] = true;
            }
        }
        lua_settop( L, list_idx - 1 ); // keep the key for lua_next()
    }
}

bool is_enabled()
{
    return true;
}

void reset()
{
    json_references().clear();
    clear_saved_state();
    get_runtime().close();
}

bool load_script_file( const std::string &mod_ident, const cata_path &mod_root,
                       const cata_path &script_path )
{
    ensure_initialized();
    lua_runtime &rt = get_runtime();

    const std::filesystem::path root_fs = mod_root.get_unrelative_path();
    const std::filesystem::path script_fs = script_path.get_unrelative_path();
    if( !is_path_within_root( root_fs, script_fs ) ) {
        debugmsg( "Lua script '%s' escapes mod '%s' directory",
                  script_path.generic_u8string(), mod_ident );
        return false;
    }
    if( !file_exist( script_fs ) ) {
        debugmsg( "Lua script '%s' declared by mod '%s' does not exist",
                  script_path.generic_u8string(), mod_ident );
        return false;
    }

    rt.mod_lua_roots[mod_ident] = root_fs / "lua";

    const std::string source = read_entire_file( script_fs );
    const std::string chunk_name = "@" + script_path.generic_u8string();
    return execute_chunk_in_mod( mod_ident, chunk_name, source, nullptr );
}

bool load_mod_scripts( const std::vector<mod_id> &packs )
{
    // Close the VM only: the JSON references recorded during data load must survive
    // until check_json_references() runs.  State from an earlier game does not carry over.
    clear_saved_state();
    get_runtime().close();
    get_runtime().loading_scripts = true;
    bool all_ok = true;
    for( const mod_id &mod : packs ) {
        if( !mod.is_valid() || mod->lua_scripts.empty() ) {
            continue;
        }
        for( const std::string &rel_script : mod->lua_scripts ) {
            if( !is_safe_mod_script_relpath( rel_script ) ) {
                debugmsg( "Mod '%s' declared invalid lua_scripts path '%s'",
                          mod.str(), rel_script );
                all_ok = false;
                continue;
            }
            const cata_path full_path = mod->path / rel_script;
            if( !load_script_file( mod.str(), mod->path, full_path ) ) {
                all_ok = false;
            }
        }
    }
    return finish_script_load( nullptr ) && all_ok;
}

bool load_chunk_for_test( const std::string &mod_ident, const std::string &chunk_name,
                          const std::string &code, std::string *error_out )
{
    return execute_chunk_in_mod( mod_ident, chunk_name, code, error_out );
}

bool load_mod_chunks_for_test( const std::vector<std::pair<std::string, std::string>> &mod_chunks,
                               std::string *error_out )
{
    ensure_initialized();
    get_runtime().loading_scripts = true;
    for( const std::pair<std::string, std::string> &mc : mod_chunks ) {
        if( !execute_chunk_in_mod( mc.first, mc.first + ".lua", mc.second, error_out ) ) {
            get_runtime().loading_scripts = false;
            return false;
        }
    }
    return finish_script_load( error_out );
}

bool has_handler( const std::string &name )
{
    lua_runtime &rt = get_runtime();
    if( rt.L == nullptr ) {
        return false;
    }
    lua_State *L = rt.L;
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_handlers );
    lua_pushlstring( L, name.data(), name.size() );
    lua_rawget( L, -2 );
    const bool found = lua_type( L, -1 ) == LUA_TFUNCTION;
    lua_pop( L, 2 );
    return found;
}

void set_menu_answers_for_test( const std::vector<int> &answers )
{
    menu_test_state &test = menu_test();
    test.active = true;
    test.answers = answers;
    test.last = menu_for_test();
}

void clear_menu_answers_for_test()
{
    menu_test() = menu_test_state();
}

menu_for_test last_menu_for_test()
{
    return menu_test().last;
}

bool has_query( const std::string &name )
{
    lua_runtime &rt = get_runtime();
    if( rt.L == nullptr ) {
        return false;
    }
    lua_State *L = rt.L;
    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_queries );
    lua_pushlstring( L, name.data(), name.size() );
    lua_rawget( L, -2 );
    const bool found = lua_type( L, -1 ) == LUA_TFUNCTION;
    lua_pop( L, 2 );
    return found;
}

void check_json_references()
{
    for( const std::pair<std::string, ref_kind> &ref : json_references() ) {
        const std::string &name = ref.first;
        if( ref.second == ref_kind::handler ) {
            if( has_handler( name ) ) {
                continue;
            }
            debugmsg( "run_lua names Lua handler '%s', but no loaded mod script registers it%s.  "
                      "Add \"late_bound\": true if it is registered after data load.", name,
                      has_query( name ) ? " (a query of that name exists)" : "" );
        } else {
            if( has_query( name ) ) {
                continue;
            }
            debugmsg( "A lua condition or lua() call names Lua query '%s', but no loaded mod script "
                      "registers it%s.  Add \"late_bound\": true to a lua condition whose query is "
                      "registered after data load.",
                      name, has_handler( name ) ? " (a handler of that name exists)" : "" );
        }
    }
}

std::size_t memory_limit_bytes()
{
    return get_runtime().mem.limit;
}

void set_memory_limit_bytes( std::size_t bytes )
{
    get_runtime().mem.limit = bytes;
}

std::size_t memory_used_bytes()
{
    return get_runtime().mem.used;
}

int instruction_limit()
{
    return get_runtime().inst_limit;
}

void set_instruction_limit( int limit )
{
    get_runtime().inst_limit = std::max( 1, limit );
}

int map_query_budget()
{
    return get_runtime().map_budget_limit;
}

void set_map_query_budget( int tiles )
{
    get_runtime().map_budget_limit = std::max( 0, tiles );
}

bool run_handler( const std::string &name, dialogue &d, const arg_map &args,
                  std::string *error_out )
{
    depth_guard dg( name.c_str() );
    if( !dg.ok() ) {
        if( error_out != nullptr ) {
            *error_out = "EoC/Lua maximum recursion depth exceeded";
        }
        return false;
    }

    lua_runtime &rt = get_runtime();
    if( rt.L == nullptr ) {
        const std::string err = "Lua handler '" + name + "' called with no Lua scripts loaded";
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "%s", err );
        }
        return false;
    }

    lua_State *L = rt.L;
    const int top = lua_gettop( L );
    on_out_of_scope restore_stack( [L, top]() {
        lua_settop( L, top );
    } );

    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_handlers );
    lua_pushlstring( L, name.data(), name.size() );
    lua_rawget( L, -2 );
    lua_remove( L, -2 );
    if( lua_type( L, -1 ) != LUA_TFUNCTION ) {
        const std::string err = "Unknown Lua handler '" + name + "'";
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "%s", err );
        }
        return false;
    }

    lua_call_scope_guard scope( rt );
    push_context_ud( L, scope.scope_id, &d, &d, false );
    push_arg_map( L, args );

    const int rc = pcall_with_traceback( L, 2, 1 );
    if( rc != LUA_OK ) {
        const char *msg = lua_tostring( L, -1 );
        const std::string err = msg ? msg : "Lua handler runtime error";
        if( rc == LUA_ERRMEM ) {
            lua_settop( L, top );
            lua_gc( L, LUA_GCCOLLECT, 0 );
        }
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "Lua handler '%s' error: %s", name, err );
        }
        return false;
    }

    // If the handler returned a string-keyed table, write its entries into `d`'s context.
    if( lua_istable( L, -1 ) ) {
        try {
            const global_variables::impl_t ret_vars = read_vars_table( L, -1 );
            for( const auto &kv : ret_vars ) {
                d.set_value( kv.first, kv.second );
            }
        } catch( const std::exception &ex ) {
            if( error_out != nullptr ) {
                *error_out = ex.what();
            } else {
                debugmsg( "Lua handler '%s' invalid return table: %s", name, ex.what() );
            }
            return false;
        }
    }
    return true;
}

bool eval_condition( const std::string &name, const_dialogue const &d, const arg_map &args,
                     std::string *error_out )
{
    depth_guard dg( name.c_str() );
    if( !dg.ok() ) {
        if( error_out != nullptr ) {
            *error_out = "EoC/Lua maximum recursion depth exceeded";
        }
        return false;
    }

    lua_runtime &rt = get_runtime();
    if( rt.L == nullptr ) {
        const std::string err = "Lua query '" + name + "' called with no Lua scripts loaded";
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "%s", err );
        }
        return false;
    }

    lua_State *L = rt.L;
    const int top = lua_gettop( L );
    on_out_of_scope restore_stack( [L, top]() {
        lua_settop( L, top );
    } );

    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_queries );
    lua_pushlstring( L, name.data(), name.size() );
    lua_rawget( L, -2 );
    lua_remove( L, -2 );
    if( lua_type( L, -1 ) != LUA_TFUNCTION ) {
        const std::string err = "Unknown Lua query '" + name + "'";
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "%s", err );
        }
        return false;
    }

    lua_call_scope_guard scope( rt );
    push_context_ud( L, scope.scope_id, nullptr, &d, true );
    push_arg_map( L, args );

    const int rc = pcall_with_traceback( L, 2, 1 );
    if( rc != LUA_OK ) {
        const char *msg = lua_tostring( L, -1 );
        const std::string err = msg ? msg : "Lua condition query error";
        if( rc == LUA_ERRMEM ) {
            lua_settop( L, top );
            lua_gc( L, LUA_GCCOLLECT, 0 );
        }
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "Lua condition '%s' error: %s", name, err );
        }
        return false;
    }
    return lua_toboolean( L, -1 ) != 0;
}

double eval_math( const std::string &name, const_dialogue const &d,
                  const std::vector<diag_value> &params, std::string *error_out )
{
    depth_guard dg( name.c_str() );
    if( !dg.ok() ) {
        if( error_out != nullptr ) {
            *error_out = "EoC/Lua maximum recursion depth exceeded";
        }
        return 0.0;
    }

    lua_runtime &rt = get_runtime();
    if( rt.L == nullptr ) {
        const std::string err = "Lua math query '" + name + "' called with no Lua scripts loaded";
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "%s", err );
        }
        return 0.0;
    }

    lua_State *L = rt.L;
    const int top = lua_gettop( L );
    on_out_of_scope restore_stack( [L, top]() {
        lua_settop( L, top );
    } );

    lua_getfield( L, LUA_REGISTRYINDEX, reg_key_queries );
    lua_pushlstring( L, name.data(), name.size() );
    lua_rawget( L, -2 );
    lua_remove( L, -2 );
    if( lua_type( L, -1 ) != LUA_TFUNCTION ) {
        const std::string err = "Unknown Lua query '" + name + "'";
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "%s", err );
        }
        return 0.0;
    }

    lua_call_scope_guard scope( rt );
    push_context_ud( L, scope.scope_id, nullptr, &d, true );
    try {
        for( const diag_value &p : params ) {
            push_diag_value( L, p );
        }
    } catch( const std::exception &ex ) {
        if( error_out != nullptr ) {
            *error_out = ex.what();
        } else {
            debugmsg( "Lua math '%s' argument error: %s", name, ex.what() );
        }
        return 0.0;
    }

    const int rc = pcall_with_traceback( L, static_cast<int>( params.size() ) + 1, 1 );
    if( rc != LUA_OK ) {
        const char *msg = lua_tostring( L, -1 );
        const std::string err = msg ? msg : "Lua math query error";
        if( rc == LUA_ERRMEM ) {
            lua_settop( L, top );
            lua_gc( L, LUA_GCCOLLECT, 0 );
        }
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "Lua math '%s' error: %s", name, err );
        }
        return 0.0;
    }

    if( lua_type( L, -1 ) != LUA_TNUMBER ) {
        const std::string err = "Lua math query '" + name + "' must return a number (got " +
                                lua_typename( L, lua_type( L, -1 ) ) + ")";
        if( error_out != nullptr ) {
            *error_out = err;
        } else {
            debugmsg( "%s", err );
        }
        return 0.0;
    }
    return static_cast<double>( lua_tonumber( L, -1 ) );
}

#else // !(defined(CATA_LUA) && CATA_LUA)

void event_forwarder::notify( const cata::event & )
{
}

void event_forwarder::notify( const cata::event &, std::unique_ptr<talker>,
                              std::unique_ptr<talker> )
{
}

bool has_event_handler( event_type )
{
    return false;
}

void remove_event_handlers_for_test( const std::string & )
{
}

bool is_enabled()
{
    return false;
}

void reset()
{
    json_references().clear();
    clear_saved_state();
}

void serialize_state( JsonOut &jsout )
{
    write_saved_state_member( jsout );
}

void unserialize_state( const JsonObject &data )
{
    clear_saved_state();
    if( !data.has_member( "lua_state" ) ) {
        return;
    }
    JsonObject state = data.get_object( "lua_state" );
    state.allow_omitted_members();
    for( const JsonMember jm : state ) {
        try {
            saved_state_texts()[jm.name()] = json_value_text( jm );
        } catch( const JsonError &err ) {
            debugmsg( "Lua state of mod '%s' could not be read: %s", jm.name(), err.what() );
        }
    }
}

void check_json_references()
{
    // Mods with lua_scripts already raise an error in load_mod_scripts() when CATA_LUA=0.
}

bool load_script_file( const std::string &mod_ident, const cata_path & /*mod_root*/,
                       const cata_path &script_path )
{
    debugmsg( "Mod '%s' requires Lua script '%s', but this build was compiled with CATA_LUA=0.",
              mod_ident, script_path.generic_u8string() );
    return false;
}

bool load_mod_scripts( const std::vector<mod_id> &packs )
{
    clear_saved_state();
    bool ok = true;
    for( const mod_id &mod : packs ) {
        if( !mod.is_valid() || mod->lua_scripts.empty() ) {
            continue;
        }
        if( mod->lua_optional ) {
            DebugLog( D_INFO, D_MAIN ) << "Mod '" << mod.str() <<
                                       "' loads without its Lua scripts: this build was compiled with CATA_LUA=0.";
            continue;
        }
        debugmsg( "Mod '%s' requires Lua support (lua_scripts), but this build was compiled with CATA_LUA=0.",
                  mod.str() );
        ok = false;
    }
    return ok;
}

bool load_chunk_for_test( const std::string & /*mod_ident*/, const std::string & /*chunk_name*/,
                          const std::string & /*code*/, std::string *error_out )
{
    if( error_out != nullptr ) {
        *error_out = "Lua support is disabled (CATA_LUA=0)";
    }
    return false;
}

bool load_mod_chunks_for_test( const std::vector<std::pair<std::string, std::string>> &
                               /*mod_chunks*/, std::string *error_out )
{
    if( error_out != nullptr ) {
        *error_out = "Lua support is disabled (CATA_LUA=0)";
    }
    return false;
}

bool has_handler( const std::string & /*name*/ )
{
    return false;
}

void set_menu_answers_for_test( const std::vector<int> & )
{
}

void clear_menu_answers_for_test()
{
}

menu_for_test last_menu_for_test()
{
    return menu_for_test();
}

bool has_query( const std::string & /*name*/ )
{
    return false;
}

std::size_t memory_limit_bytes()
{
    return 0U;
}

void set_memory_limit_bytes( std::size_t /*bytes*/ )
{
}

std::size_t memory_used_bytes()
{
    return 0U;
}

int instruction_limit()
{
    return 0;
}

void set_instruction_limit( int /*limit*/ )
{
}

int map_query_budget()
{
    return 0;
}

void set_map_query_budget( int /*tiles*/ )
{
}

bool run_handler( const std::string &name, dialogue & /*d*/, const arg_map & /*args*/,
                  std::string *error_out )
{
    const std::string err = "Lua handler '" + name + "' called, but CATA_LUA=0";
    if( error_out != nullptr ) {
        *error_out = err;
    } else {
        debugmsg( "%s", err );
    }
    return false;
}

bool eval_condition( const std::string &name, const_dialogue const & /*d*/,
                     const arg_map & /*args*/, std::string *error_out )
{
    const std::string err = "Lua condition '" + name + "' evaluated, but CATA_LUA=0";
    if( error_out != nullptr ) {
        *error_out = err;
    } else {
        debugmsg( "%s", err );
    }
    return false;
}

double eval_math( const std::string &name, const_dialogue const & /*d*/,
                  const std::vector<diag_value> & /*params*/, std::string *error_out )
{
    const std::string err = "Lua math query '" + name + "' evaluated, but CATA_LUA=0";
    if( error_out != nullptr ) {
        *error_out = err;
    } else {
        debugmsg( "%s", err );
    }
    return 0.0;
}

#endif // defined(CATA_LUA) && CATA_LUA

} // namespace cata_lua
