// h2macos: borrowed from Hell2Modding src/lua_extensions/lua_manager_extension.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE). Divergences are marked "h2macos:".
#include "lua_manager_extension.hpp"
#include "h2macos/mod_path.hpp" // h2macos: Mod path normalisation

#include "bindings/gui_ext.hpp"
#include "bindings/hades/data.hpp"
#include <lua/bindings/memory.hpp>
#include <h2macos/mod_patches.hpp>
#include "bindings/hades/draw.hpp"
#include "bindings/hades/tethers.hpp"
#include "bindings/hades/audio.hpp"
#include "bindings/hades/inputs.hpp"
#include "bindings/lpeg.hpp"
#include "bindings/paths_ext.hpp"
#include "lua_module_ext.hpp"
#include <hooks/hooking.hpp>
#include <hades2/pdb_symbol_map.hpp>
// h2macos: no discord, audio, draw, extent, gpk, tethers, luasocket or tolk bindings in the first slice; their
// functions raise "not yet supported on macOS" errors instead (see init_lua_api; draw_* live in rom.data).

namespace big::lua_manager_extension
{
	static void delete_everything()
	{
		std::scoped_lock l(g_manager_mutex);

		lua::hades::inputs::vanilla_key_callbacks.clear();
		// h2macos: rom.memory dynamic_hook callbacks live in this state too; upstream keeps them in module data (#22).
		lua::memory::release_dynamic_hook_callbacks();

		g_is_lua_state_valid = false;

		g_lua_manager_instance.reset();

		LOG(INFO) << "state is no longer valid!";
	}

	static int the_state_is_going_down(lua_State* L)
	{
		delete_everything();

		return 0;
	}

	void init_lua_manager(sol::state_view& state, sol::table& lua_ext)
	{
		init_lua_state(state, lua_ext);
		init_lua_api(state, lua_ext);
	}

	static int open_debug_lib(lua_State* L)
	{
		luaL_requiref(L, "_rom_debug", luaopen_debug, 1 /*Leaves a copy of the module on the stack.*/);

		// Number of elements on the stack.
		return 1;
	}

	// Mods listed here may use all blocked functions
	// Use the mod GUID as it appears in the plugins folder ("AuthorName-ModName")
	static constexpr const char* allowlisted_mods[] = {
		"Enderclem-CG3HBuilder",
		"zerp-MelSkin",
	};

	static bool is_mod_allowlisted(const char* source)
	{
		if (!source)
		{
			return false;
		}

		// Source paths look like: @.../plugins/AuthorName-ModName/file.lua
		const char* plugins_pos = strstr(source, "plugins\\");
		if (!plugins_pos)
		{
			plugins_pos = strstr(source, "plugins/");
		}
		if (!plugins_pos)
		{
			return false;
		}

		const char* mod_start = plugins_pos + 8;
		const char* mod_end   = mod_start;
		while (*mod_end && *mod_end != '/' && *mod_end != '\\')
		{
			mod_end++;
		}

		size_t mod_len = mod_end - mod_start;

		for (const auto& allowed : allowlisted_mods)
		{
			if (strlen(allowed) == mod_len && strncmp(mod_start, allowed, mod_len) == 0)
			{
				return true;
			}
		}

		return false;
	}

	// Upvalue 1: function name string, Upvalue 2: original function
	static int blocked_lua_function(lua_State* L)
	{
		// Check if the direct caller is an allowlisted mod
		lua_Debug ar;
		if (lua_getstack(L, 1, &ar))
		{
			lua_getinfo(L, "S", &ar);
			if (is_mod_allowlisted(ar.source))
			{
				// Forward to the original function with all arguments
				int nargs = lua_gettop(L);
				lua_pushvalue(L, lua_upvalueindex(2));
				lua_insert(L, 1);
				lua_call(L, nargs, LUA_MULTRET);
				return lua_gettop(L);
			}
		}

		const char* name = lua_tostring(L, lua_upvalueindex(1));
		return luaL_error(L, "%s() is not available", name);
	}

	struct sandbox_entry
	{
		const char* table; // table name, or nullptr for globals
		const char* field; // function name within the table (or global name)
	};

	static constexpr sandbox_entry blocked_functions[] = {
		{"os", "execute"},
		{"io", "popen"},
		{"package", "loadlib"},
	};

	static void sandbox_lua_state(lua_State* L)
	{
		for (const auto& entry : blocked_functions)
		{
			if (entry.table)
			{
				lua_getglobal(L, entry.table);
				if (lua_istable(L, -1))
				{
					lua_getfield(L, -1, entry.field);
					lua_pushfstring(L, "%s.%s", entry.table, entry.field);
					lua_pushvalue(L, -2);
					lua_pushcclosure(L, blocked_lua_function, 2);
					lua_setfield(L, -3, entry.field);
					lua_pop(L, 1);
				}
				lua_pop(L, 1);
			}
			else
			{
				lua_getglobal(L, entry.field);
				lua_pushstring(L, entry.field);
				lua_pushvalue(L, -2);
				lua_pushcclosure(L, blocked_lua_function, 2);
				lua_setglobal(L, entry.field);
				lua_pop(L, 1);
			}
		}
	}

	// h2macos: upstream replaces io.open and luaL_loadfilex with _wfopen versions so UTF-8 paths work on Windows.
	// macOS paths are UTF-8 already. What Mac needs instead is Mod path handling (ADR 0003): mods are written on
	// Windows and pass paths with '\\' separators, so path arguments are normalised to '/' before the original runs.

	// Upvalue 1: original function, upvalue 2: how many leading string arguments are paths.
	static int mod_path_wrapper(lua_State* L)
	{
		const int path_args = (int)lua_tointeger(L, lua_upvalueindex(2));
		for (int i = 1; i <= path_args && i <= lua_gettop(L); i++)
		{
			if (lua_type(L, i) == LUA_TSTRING)
			{
				const auto fixed = h2_mod_path(lua_tostring(L, i));
				lua_pushlstring(L, fixed.data(), fixed.size());
				lua_replace(L, i);
			}
		}
		const int nargs = lua_gettop(L);
		lua_pushvalue(L, lua_upvalueindex(1));
		lua_insert(L, 1);
		lua_call(L, nargs, LUA_MULTRET);
		return lua_gettop(L);
	}

	// h2macos: loadfile with Mod path normalisation, plus Known mod patches (h2macos/mod_patches.hpp): a listed mod
	// file is read, patched and compiled here with luaL_loadbufferx, keeping loadfile's chunk name, mode and env.
	// Upvalue 1: the original loadfile.
	static int h2_loadfile_wrapper(lua_State* L)
	{
		if (lua_type(L, 1) == LUA_TSTRING)
		{
			const auto path = h2_mod_path(lua_tostring(L, 1));
			lua_pushlstring(L, path.data(), path.size());
			lua_replace(L, 1);

			std::string patched;
			if (h2macos::mod_patches::apply(path, patched))
			{
				const char* mode       = luaL_optstring(L, 2, "bt");
				const bool has_env     = !lua_isnone(L, 3);
				const std::string name = "@" + path;
				if (luaL_loadbufferx(L, patched.data(), patched.size(), name.c_str(), mode) != LUA_OK)
				{
					lua_pushnil(L);
					lua_insert(L, -2);
					return 2; // nil, message (as loadfile)
				}
				if (has_env)
				{
					lua_pushvalue(L, 3);
					if (!lua_setupvalue(L, -2, 1)) // the chunk's first upvalue is _ENV
					{
						lua_pop(L, 1);
					}
				}
				return 1;
			}
		}
		const int nargs = lua_gettop(L);
		lua_pushvalue(L, lua_upvalueindex(1));
		lua_insert(L, 1);
		lua_call(L, nargs, LUA_MULTRET);
		return lua_gettop(L);
	}

	static void wrap_mod_path_function(lua_State* L, const char* table, const char* field, int path_args)
	{
		if (table)
		{
			lua_getglobal(L, table);
			if (!lua_istable(L, -1))
			{
				lua_pop(L, 1);
				return;
			}
		}
		else
		{
			lua_pushglobaltable(L);
		}
		lua_getfield(L, -1, field);
		if (lua_isfunction(L, -1))
		{
			lua_pushinteger(L, path_args);
			lua_pushcclosure(L, mod_path_wrapper, 2);
			lua_setfield(L, -2, field);
		}
		else
		{
			lua_pop(L, 1);
		}
		lua_pop(L, 1);
	}

	void init_lua_state(sol::state_view& state, sol::table& lua_ext)
	{
		// Register our cleanup functions when the state get destroyed.
		{
			sol::table my_takedown_metatable                           = state.create_table_with();
			my_takedown_metatable[sol::meta_function::garbage_collect] = the_state_is_going_down;
			sol::table my_takedown_table                               = lua_ext.create_named(
                std::format("..{}\xF0\x9F\x8F\xB4 \xF0\x9F\x8F\xB4 \xF0\x9F\x8F\xB4 \xF0\x9F\x8F\xB4 \xF0\x9F\x8F\xB4", rom::g_project_name),
                sol::metatable_key,
                my_takedown_metatable);
		}

		// clang-format off
		state.open_libraries(
			sol::lib::package,
			sol::lib::os,
			sol::lib::debug,
			sol::lib::io);
		// clang-format on

		lua_pushcfunction(state.lua_state(), open_debug_lib);
		lua_setglobal(state.lua_state(), "_rom_open_debug");

		auto L = state.lua_state();

		sandbox_lua_state(L);

		// h2macos: Mod path normalisation instead of upstream's _wfopen-based io.open / luaL_loadfilex hooks.
		wrap_mod_path_function(L, "io", "open", 1);
		wrap_mod_path_function(L, "io", "lines", 1);
		wrap_mod_path_function(L, "io", "input", 1);
		wrap_mod_path_function(L, "io", "output", 1);
		wrap_mod_path_function(L, "os", "remove", 1);
		wrap_mod_path_function(L, "os", "rename", 2);
		lua_getglobal(L, "loadfile");
		if (lua_isfunction(L, -1))
		{
			lua_pushcclosure(L, h2_loadfile_wrapper, 1);
			lua_setglobal(L, "loadfile");
		}
		else
		{
			lua_pop(L, 1);
		}
		wrap_mod_path_function(L, nullptr, "dofile", 1);
	}

	// h2macos: tables for Hell2Modding bindings not ported yet. Each function raises an error naming itself, so a
	// mod that calls one fails clearly instead of indexing nil. Names are upstream's.
	static void h2_bind_not_yet_supported(sol::table& lua_ext)
	{
		static const std::vector<std::pair<const char*, std::vector<const char*>>> tables = {
		    {"discord", {"start", "set_activity"}},
		    {"extent", {"toggle", "are_drawn"}},
		    {"gpk", {"decompress_folder", "decompress_file"}},
		    {"tolk", {"screen_read", "silence", "output", "on_button_hover", "get_lines_from_thing"}},
		};
		for (const auto& [table, functions] : tables)
		{
			auto ns = lua_ext[table].get_or_create<sol::table>();
			for (const char* fn : functions)
			{
				const std::string full = std::format("rom.{}.{}", table, fn);
				ns.set_function(fn,
				                [full](sol::this_state L, sol::variadic_args) -> int
				                {
					                return luaL_error(L, "%s is not yet supported on macOS", full.c_str());
				                });
			}
		}
	}

	void init_lua_api(sol::state_view& state, sol::table& lua_ext)
	{
		auto on_import_table = lua_ext.create_named("on_import");

		// Lua API: Function
		// Table: on_import
		// Name: pre
		// Param: function: function: signature (string file_name, current_ENV_for_this_import) return nil or _ENV
		// The passed function will be called before the game loads a .lua script from the game's Content/Scripts folder.
		// The _ENV returned (if not nil) by the passed function gives you a way to define the _ENV of this lua script.
		on_import_table.set_function("pre",
		                             [](sol::protected_function f, sol::this_environment env)
		                             {
			                             auto mod = (lua_module_ext*)lua_module::this_from(env);
			                             if (mod)
			                             {
				                             mod->m_data_ext.m_on_pre_import.push_back(f);
			                             }
		                             });

		// Lua API: Function
		// Table: on_import
		// Name: post
		// Param: function: function: signature (string file_name)
		// The passed function will be called after the game loads a .lua script from the game's Content/Scripts folder.
		on_import_table.set_function("post",
		                             [](sol::protected_function f, sol::this_environment env)
		                             {
			                             auto mod = (lua_module_ext*)lua_module::this_from(env);
			                             if (mod)
			                             {
				                             mod->m_data_ext.m_on_post_import.push_back(f);
			                             }
		                             });

		// Let's keep that list sorted the same as the solution file explorer
		// h2macos: only the first slice's bindings; the rest raise "not yet supported on macOS" (ADR 0003 pattern).
		h2_bind_not_yet_supported(lua_ext);
		lua::hades::audio::bind(lua_ext);
		lua::hades::data::bind(state, lua_ext);
		lua::hades::draw::bind(state, lua_ext);
		lua::hades::inputs::bind(state, lua_ext);
		lua::hades::tethers::bind(state, lua_ext);
		lua::gui_ext::bind(lua_ext);
		lua::lpeg::bind(lua_ext);
		lua::paths_ext::bind(lua_ext);
	}
} // namespace big::lua_manager_extension
