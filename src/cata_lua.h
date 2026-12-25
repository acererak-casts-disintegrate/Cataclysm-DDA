#pragma once
#ifndef CATA_SRC_CATA_LUA_H
#define CATA_SRC_CATA_LUA_H

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "event_subscriber.h"
#include "math_parser_diag_value.h"
#include "type_id.h"

class JsonObject;
class JsonOut;
class cata_path;
struct const_dialogue;
struct dialogue;
enum class event_type : int;

namespace cata_lua
{

// Returns true when built with CATA_LUA=1.
bool is_enabled();

// Shared cross-language recursion depth guard covering EoC activation,
// EoC condition checks (test_condition / f_test_eoc), and all EoC <-> Lua
// bridge entries.  Stored outside dialogue objects because f_run_eocs builds
// fresh dialogues without copying callstack.
class depth_guard
{
    public:
        static constexpr int default_max_depth = 256;

        explicit depth_guard( const char *context_label );
        ~depth_guard();

        depth_guard( const depth_guard & ) = delete;
        depth_guard &operator=( const depth_guard & ) = delete;

        bool ok() const {
            return entered_;
        }

        static int current_depth();
        static int max_depth();
        static void set_max_depth( int limit );

    private:
        bool entered_ = false;
};

// VM lifecycle tied to DynamicDataLoader / game::load_packs.
// reset() also forgets the Lua names recorded from JSON; load_mod_scripts() keeps them.
void reset();
bool load_mod_scripts( const std::vector<mod_id> &packs );
bool load_script_file( const std::string &mod_ident, const cata_path &mod_root,
                       const cata_path &script_path );

// Test and diagnostic helpers.
bool load_chunk_for_test( const std::string &mod_ident, const std::string &chunk_name,
                          const std::string &code, std::string *error_out = nullptr );
// Runs each { mod ident, code } chunk as one script load, as load_mod_scripts() does, then
// the cata.on_loaded() callbacks they queued.  Keeps the existing VM and registrations.
bool load_mod_chunks_for_test( const std::vector<std::pair<std::string, std::string>> &mod_chunks,
                               std::string *error_out = nullptr );
bool has_handler( const std::string &name );
bool has_query( const std::string &name );

// A ctx:menu() as the script built it, recorded for tests.
struct menu_for_test {
    struct entry {
        std::string text;
        std::string desc;
        // Why the entry cannot be chosen; empty when it can.
        std::string disabled;
        int key = -1;
    };
    std::string title;
    bool allow_cancel = true;
    // 1-based entry the menu opens on; 0 for the default.
    int selected = 0;
    std::vector<entry> entries;
};
// From this call until clear_menu_answers_for_test(), ctx:menu() shows nothing for the player
// and takes the next queued answer instead: a 1-based entry index, or 0 to cancel.  A menu
// with no answer left raises a Lua error.
void set_menu_answers_for_test( const std::vector<int> &answers );
void clear_menu_answers_for_test();
// The last menu a script opened for the player while test answers were active.
menu_for_test last_menu_for_test();

// Event-bus subscriber that runs cata.on_event() handlers.  game subscribes it after
// eoc_events, so a handler sees an event after every EVENT EoC has run on it.  Events with
// no handler are skipped without entering Lua.
class event_forwarder : public event_subscriber
{
    public:
        void notify( const cata::event &e ) override;
        void notify( const cata::event &e, std::unique_ptr<talker> alpha,
                     std::unique_ptr<talker> beta ) override;
};

// True while some loaded script has an enabled cata.on_event() handler for this type.
bool has_event_handler( event_type type );
// Drops every cata.on_event() handler that mod_ident registered, for test cleanup.
void remove_event_handlers_for_test( const std::string &mod_ident );

// Saved state.  Each mod's `cata.store` table is written as `"lua_state": { mod: state }` in
// the player save, beside the EoC global variables.  A store holds booleans, strings,
// numbers and tables with either string keys or the keys 1 to n; anything else is refused
// with a debugmsg, and that mod's last saved state is written instead.  State of a mod that
// is not loaded is written back unchanged.
void serialize_state( JsonOut &jsout );
// Empties every store, then refills each from the save's "lua_state" member, if any.
void unserialize_state( const JsonObject &data );

// Kind of Lua callable that JSON refers to by name.
enum class ref_kind : int {
    handler, // `run_lua` effect
    query    // `lua` condition, `lua()` math function
};

// Records a Lua name referenced from JSON (`run_lua`, `lua`, `lua('literal')`) so that
// check_json_references() can confirm a loaded mod script registered it.
void note_json_reference( const std::string &name, ref_kind kind );

// Raises a debugmsg for every recorded JSON reference that no loaded script registered.
// Called from DynamicDataLoader::check_consistency(), after load_mod_scripts().
void check_json_references();

// Runtime resource limits (defaults: 32 MiB memory, 500,000 instructions/call).
std::size_t memory_limit_bytes();
void set_memory_limit_bytes( std::size_t bytes );
std::size_t memory_used_bytes();
int instruction_limit();
void set_instruction_limit( int limit );
// Map tiles the map and creature queries may visit per call into Lua (default 250,000).
int map_query_budget();
void set_map_query_budget( int tiles );

// Named argument map passed from EoC JSON into Lua handlers/queries.
using arg_map = std::unordered_map<std::string, diag_value>;

// Parsed JSON call specification shared by EoC `run_lua` and `lua` conditions.
struct lua_call_spec {
    using arg_eval_fn = std::function<diag_value( const_dialogue const & )>;

    std::string handler;
    std::vector<std::pair<std::string, arg_eval_fn>> args;

    // `kind` decides which registry check_json_references() looks in.  A `"late_bound": true`
    // key (beside a string handler, or inside the object form) skips that check, for names
    // registered after data load, e.g. by tests.
    void load( const JsonObject &jo, std::string_view member, ref_kind kind );
    arg_map evaluate_args( const_dialogue const &d ) const;
};

// Action entry point for EoC `run_lua`.
// Context writes via ctx:set_context() or a returned string-keyed table land in `d`.
bool run_handler( const std::string &name, dialogue &d, const arg_map &args = {},
                  std::string *error_out = nullptr );

// Read-only query entry point for EoC `lua` condition.
bool eval_condition( const std::string &name, const_dialogue const &d, const arg_map &args = {},
                     std::string *error_out = nullptr );

// Read-only query entry point for `lua(name, ...)` in math expressions and jmath.
double eval_math( const std::string &name, const_dialogue const &d,
                  const std::vector<diag_value> &params, std::string *error_out = nullptr );

} // namespace cata_lua

#endif // CATA_SRC_CATA_LUA_H
