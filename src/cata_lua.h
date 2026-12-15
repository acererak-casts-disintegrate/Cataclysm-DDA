#pragma once
#ifndef CATA_SRC_CATA_LUA_H
#define CATA_SRC_CATA_LUA_H

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "math_parser_diag_value.h"
#include "type_id.h"

class JsonObject;
class cata_path;
struct const_dialogue;
struct dialogue;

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
