// Hell2Pomegranate: borrowed from Hell2Modding src/hades2/hades_lua.hpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once

// Hell2Pomegranate: no discord/discord_presence.hpp (Discord Rich Presence is outside the first slice).
#include "hell2pomegranate/lua_lock.hpp" // Hell2Pomegranate: #101
#include "fatal.h" // Hell2Pomegranate
#include "hooks/hooking.hpp"
#include "lua_extensions/lua_manager_extension.hpp"
#include "hell2pomegranate/crash_lua.hpp" // Hell2Pomegranate: crash reports (#81)

#include <hades2/pdb_symbol_map.hpp>
#include <lua_extensions/lua_module_ext.hpp>
// Hell2Pomegranate: no version.hpp; the loader identity's version is the target upstream's release (ADR 0003).
namespace big::version
{
	inline const char* VERSION_NUMBER = "1.0.125"; // Hell2Modding a800697 shipped as 1.0.125 on Thunderstore
}

// Hell2Pomegranate: no Lua internals here. There is one Lua in the process, the game's, so the luaO_nilobject /
// dummynode redirection below is not needed (#5).

enum class lovely_PatchTableLoadResultEnum : int32_t
{
	Ok                  = 0,
	CannotReadModDir    = 1,
	BadDirEntry         = 2,
	CannotReadLovelyDir = 3,
	StripPrefixFailed   = 4,
	MissingParentDir    = 5,
	FileReadFailed      = 6,
	ParseError          = 7,
};

enum class lovely_ApplyBufferPatchesResultEnum : int32_t
{
	Ok                            = 0,
	ChunkNameInvalid              = 1,
	ModDirNameInvalid             = 2,
	ByteBufferInvalid             = 3,
	NoFreeNeededUseOriginalBuffer = 4,
	DumpDirCreationFailed         = 5,
	DumpFileWriteFailed           = 6,
	DumpMetaWriteFailed           = 7,
	BufferAllocationFailed        = 8,
};

struct lovely_ApplyBufferPatchesResult
{
	char *data_ptr;
	size_t data_len;
	lovely_ApplyBufferPatchesResultEnum status;
};

extern "C"
{
	lovely_PatchTableLoadResultEnum lovely_init(const char *plugins_directory_path_ptr);
	// Hell2Pomegranate: lovely patches from local mods (#108). The arrays are C string arrays (argv-like); a null
	// array with length 0 means empty. local_dirs are mod root folders in load order; skip_names are installed mod
	// folder names to skip, matched ASCII case-insensitively.
	lovely_PatchTableLoadResultEnum lovely_init_with_local_mods(const char *plugins_directory_path_ptr,
	                                                            const char **local_dirs_ptr,
	                                                            size_t local_dirs_len,
	                                                            const char **skip_names_ptr,
	                                                            size_t skip_names_len);
	lovely_ApplyBufferPatchesResult *lovely_apply_buffer_patches(const char *buf_ptr, size_t size, const char *name_ptr, const char *plugins_directory_path_ptr);
}

extern "C"
{
	// Hell2Pomegranate: upstream logs a stack trace through its SEH exception handler. Here the panic message is
	// logged, a crash report is written with the Lua traceback (#81), and an alert is shown before the stop.
	inline int lua_panic_debug(lua_State* L)
	{
		const char* message = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "(no message)";
		LOG(ERROR) << "Lua panic: " << message;
		Logger::FlushQueue();
		h2_crash_report_lua_panic(L, message);
		h2_fatal_stop(message);
	}
}

namespace big::hades::lua
{

	inline void hook_in(lua_State *L)
	{
		std::scoped_lock l(lua_manager_extension::g_manager_mutex);

		/*while (!IsDebuggerPresent())
		{
			Sleep(1000);
		}*/

		// Hell2Pomegranate: no luaO_nilobject / dummynode redirection: there is no second Lua copy (#5).

		lua_manager_extension::g_lua_manager_instance = std::make_unique<lua_manager>(
		    L,
		    big::version::VERSION_NUMBER,
		    g_file_manager.get_project_folder("config"),
		    g_file_manager.get_project_folder("plugins_data"),
		    g_file_manager.get_project_folder("plugins"),
		    [](sol::state_view &state, sol::table &lua_ext)
		    {
			    lua_manager_extension::init_lua_manager(state, lua_ext);
		    },
		    [](sol::state_view &state) -> sol::environment
		    {
			    // rom.game = _G
			    state[rom::g_lua_api_namespace]["game"] = state["_G"];

			    // local plugin_G = {}
			    sol::table plugin_G = state.create_table();

			    sol::table all_g = state["_G"];
			    for (const auto &[k, v] : all_g)
			    {
				    if (k.is<const char *>())
				    {
					    auto key_str = k.as<const char *>();
					    // Bad heuristic for filtering out native functions from the game code
					    if (!std::isupper(static_cast<unsigned char>(key_str[0])))
					    {
						    plugin_G[k] = v;
					    }
				    }
				    else
				    {
					    plugin_G[k] = v;
				    }
			    }

			    // plugin_G.rom = rom
			    plugin_G[rom::g_lua_api_namespace] = state[rom::g_lua_api_namespace];

			    // plugin_G._G = plugin_G
			    plugin_G["_G"] = plugin_G;

			    // when you give plugins an _ENV, plugin_G is the __index instead
			    return sol::environment(state, sol::create, plugin_G);
		    });

		lua_manager_extension::g_lua_manager_instance->init<lua_module_ext>(true);

		sol::state_view(lua_manager_extension::g_lua_manager_instance->lua_state()).set_panic(lua_panic_debug);

		lua_manager_extension::g_is_lua_state_valid = true;
		LOG(INFO) << "state is valid";
	}

	inline sol::optional<sol::environment> env_to_add;

	inline int hook_game_lua_pcallk(lua_State *L, int nargs, int nresults, int errfunc, int ctx, lua_CFunction k)
	{
		// Hell2Pomegranate: the lock of Hell2Modding main.cpp:1139-1141 (#101). See hell2pomegranate/lua_lock.hpp.
		std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);

		if (env_to_add.has_value() && env_to_add.value().valid())
		{
			sol::set_environment(env_to_add.value(), sol::stack_reference(L, -1));
		}

		return big::g_hooking->get_original<hook_game_lua_pcallk>()(L, nargs, nresults, errfunc, ctx, k);
	}

	inline char hook_sgg_ScriptManager_Load(const char *scriptFile)
	{
		std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);

		if (scriptFile)
		{
			if (!strcmp(scriptFile, "Main.lua"))
			{
				lua_State** iface = big::hades2_symbol_to_address["sgg::ScriptManager::LuaInterface"].as<lua_State**>();
				if (iface && *iface)
				{
					hook_in(*iface);
				}
				else
				{
					LOG(ERROR) << "sgg::ScriptManager::LuaInterface was not found";
				}
			}

			for (const auto &mod_ : g_lua_manager->m_modules)
			{
				auto mod = (lua_module_ext *)mod_.get();
				for (const auto &cb : mod->m_data_ext.m_on_pre_import)
				{
					auto res        = cb(scriptFile, env_to_add.has_value() ? env_to_add.value() : sol::lua_nil);
					auto env_to_set = res.get<sol::optional<sol::environment>>();
					if (env_to_set && env_to_set.value() && env_to_set.value().valid())
					{
						env_to_add = env_to_set;
						LOG(INFO) << "Setting _ENV for this script to " << mod->guid();
					}
				}
			}
		}

		if (scriptFile)
		{
			LOG(DEBUG) << "Game loading lua script: " << scriptFile;
		}
		const auto res = big::g_hooking->get_original<hook_sgg_ScriptManager_Load>()(scriptFile);

		env_to_add = {};

		if (scriptFile)
		{
			for (const auto &mod_ : g_lua_manager->m_modules)
			{
				auto mod = (lua_module_ext *)mod_.get();
				for (const auto &cb : mod->m_data_ext.m_on_post_import)
				{
					cb(scriptFile);
				}
			}
		}

		return res;
	}

	// Hell2Pomegranate: the l_malloc lock of Hell2Modding main.cpp:1132-1137 (#101). See hell2pomegranate/lua_lock.hpp.
	inline void *hook_game_l_malloc(void *ud, void *ptr, size_t osize, size_t nsize)
	{
		return h2_lua_lock::locked_alloc(big::lua_manager_extension::g_manager_mutex,
		                                 big::g_hooking->get_original<hook_game_l_malloc>(),
		                                 ud,
		                                 ptr,
		                                 osize,
		                                 nsize);
	}

	// Hell2Pomegranate: no MainMenuScreen hook (it only resets Discord Rich Presence).

	inline void init_hooks()
	{
		// Hell2Pomegranate: l_malloc is a local symbol (0x10035073c in build 1.143476), so it is found by its exact name (#101).
		hooking::detour_hook_helper::add<hook_game_l_malloc>("l_malloc", big::hades2_symbol_to_address.find_mangled("_ZL8l_mallocPvS_mm"));

		hooking::detour_hook_helper::add<hook_game_lua_pcallk>("lua_pcallk", big::hades2_symbol_to_address["lua_pcallk"]);

		hooking::detour_hook_helper::add<hook_sgg_ScriptManager_Load>("ScriptManager_Load", big::hades2_symbol_to_address["sgg::ScriptManager::Load"]);
	}
} // namespace big::hades::lua
