// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/lua_manager_extension.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE). Divergences are marked "Hell2Pomegranate:".
#include "lua_manager_extension.hpp"
#include "hell2pomegranate/mod_path.hpp" // Hell2Pomegranate: Mod path normalisation
#include "hell2pomegranate/project_writes.hpp" // Hell2Pomegranate: the project folder write warning (#116)

#include "bindings/gui_ext.hpp"
#include "bindings/hades/data.hpp"
#include <lua/bindings/memory.hpp>
#include <hell2pomegranate/mod_patches.hpp>
#include <hell2pomegranate/animation_hue.hpp>
#include <hell2pomegranate/ambient_light.hpp>
#include <hell2pomegranate/model_swap.hpp>
#include "bindings/hades/draw.hpp"
#include "bindings/hades/tethers.hpp"
#include "bindings/hades/audio.hpp"
#include "bindings/hades/extent.hpp"
#include "bindings/hades/gpk.hpp"
#include "bindings/hades/inputs.hpp"
#include "bindings/lpeg.hpp"
#include "bindings/discord.hpp"
#include "bindings/luasocket/luasocket.hpp"
#include "bindings/tolk/tolk.hpp"
#include "bindings/paths_ext.hpp"
#include "lua_module_ext.hpp"
#include <hooks/hooking.hpp>
#include <hades2/pdb_symbol_map.hpp>
// Hell2Pomegranate: the rom.data functions not ported raise "not yet supported on macOS" (bindings/hades/data.cpp).

namespace big::lua_manager_extension
{
	static void delete_everything()
	{
		std::scoped_lock l(g_manager_mutex);

		lua::hades::inputs::vanilla_key_callbacks.clear();
		// Hell2Pomegranate: rom.memory dynamic_hook callbacks live in this state too; upstream keeps them in module data (#22).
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

	// Hell2Pomegranate: upstream replaces io.open and luaL_loadfilex with _wfopen versions so UTF-8 paths work on Windows.
	// macOS paths are UTF-8 already. What Mac needs instead is Mod path handling (ADR 0003): mods are written on
	// Windows and pass paths with '\\' separators, so path arguments are normalised to '/' before the original runs.

	// Hell2Pomegranate: the project folder write warning (#116). Which arguments of a wrapped function are write
	// targets. h2_project_writes::check logs a write into the project folder of a local mod. It does not stop it.
	enum class h2_write_kind : int
	{
		none        = 0, // io.lines, io.input: reads only
		io_open     = 1, // argument 1, when the mode (argument 2) opens for writing
		first_arg   = 2, // io.output with a file name, os.remove
		os_rename   = 3, // arguments 1 and 2: rename removes the old name and makes the new name
	};

	static void h2_check_writes(lua_State* L, h2_write_kind kind, const char* operation)
	{
		const auto check_arg = [&](int i)
		{
			if (lua_type(L, i) == LUA_TSTRING)
			{
				h2_project_writes::check(operation, lua_tostring(L, i));
			}
		};
		switch (kind)
		{
		case h2_write_kind::none:
			break;
		case h2_write_kind::io_open:
			if (lua_type(L, 2) == LUA_TSTRING && h2_project_writes::is_write_mode(lua_tostring(L, 2)))
			{
				check_arg(1);
			}
			break;
		case h2_write_kind::first_arg:
			check_arg(1);
			break;
		case h2_write_kind::os_rename:
			check_arg(1);
			check_arg(2);
			break;
		}
	}

	// Upvalue 1: original function, upvalue 2: how many leading string arguments are paths.
	// Hell2Pomegranate: upvalue 3: the h2_write_kind, upvalue 4: the Lua name of the function, for the log (#116).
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
		h2_check_writes(L, static_cast<h2_write_kind>(lua_tointeger(L, lua_upvalueindex(3))), lua_tostring(L, lua_upvalueindex(4)));
		const int nargs = lua_gettop(L);
		lua_pushvalue(L, lua_upvalueindex(1));
		lua_insert(L, 1);
		lua_call(L, nargs, LUA_MULTRET);
		return lua_gettop(L);
	}

	// Hell2Pomegranate: loadfile with Mod path normalisation, plus Known mod patches (hell2pomegranate/mod_patches.hpp): a listed mod
	// file is read, patched and compiled by mod_patches::load, keeping loadfile's chunk name, mode and env.
	// Upvalue 1: the original loadfile.
	static int h2_loadfile_wrapper(lua_State* L)
	{
		if (lua_type(L, 1) == LUA_TSTRING)
		{
			const auto path = h2_mod_path(lua_tostring(L, 1));
			lua_pushlstring(L, path.data(), path.size());
			lua_replace(L, 1);

			const int pushed = hell2pomegranate::mod_patches::load(L, path, luaL_optstring(L, 2, "bt"), lua_isnone(L, 3) ? 0 : 3);
			if (pushed >= 0)
			{
				return pushed; // the chunk, or nil and a message (as loadfile)
			}
		}
		const int nargs = lua_gettop(L);
		lua_pushvalue(L, lua_upvalueindex(1));
		lua_insert(L, 1);
		lua_call(L, nargs, LUA_MULTRET);
		return lua_gettop(L);
	}

	static void wrap_mod_path_function(lua_State* L, const char* table, const char* field, int path_args, h2_write_kind write_kind = h2_write_kind::none)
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
			lua_pushinteger(L, static_cast<int>(write_kind));
			lua_pushfstring(L, "%s.%s", table ? table : "_G", field);
			lua_pushcclosure(L, mod_path_wrapper, 4);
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

		// Hell2Pomegranate: Mod path normalisation instead of upstream's _wfopen-based io.open / luaL_loadfilex hooks.
		wrap_mod_path_function(L, "io", "open", 1, h2_write_kind::io_open);
		wrap_mod_path_function(L, "io", "lines", 1);
		wrap_mod_path_function(L, "io", "input", 1);
		wrap_mod_path_function(L, "io", "output", 1, h2_write_kind::first_arg);
		wrap_mod_path_function(L, "os", "remove", 1, h2_write_kind::first_arg);
		wrap_mod_path_function(L, "os", "rename", 2, h2_write_kind::os_rename);
		hell2pomegranate::animation_hue::register_private_functions(); // for the MelSkin known mod patch (#152)
		hell2pomegranate::ambient_light::register_private_functions(); // for the AmbientLightingRando known mod patch (#154)
		hell2pomegranate::model_swap::register_private_functions(); // for the MelModelSwap known mod patch (#156)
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
		lua::hades::audio::bind(lua_ext);
		lua::discord::bind(lua_ext);
		lua::hades::data::bind(state, lua_ext);
		lua::hades::draw::bind(state, lua_ext);
		lua::hades::extent::bind(state, lua_ext);
		lua::hades::inputs::bind(state, lua_ext);
		lua::hades::gpk::bind(lua_ext);
		lua::hades::tethers::bind(state, lua_ext);
		lua::luasocket::bind(lua_ext);
		lua::tolk::bind(lua_ext);
		lua::gui_ext::bind(lua_ext);
		lua::lpeg::bind(lua_ext);
		lua::paths_ext::bind(lua_ext);
	}
} // namespace big::lua_manager_extension
