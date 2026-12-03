// Glue between Hell2Pomegranate's core (proxy loader, overlay) and the borrowed ReturnOfModdingBase / Hell2Modding Lua layer
// (ADR 0003). Compiled with the borrowed code's settings (prelude, include paths), so it can use their headers.
//
// Startup follows Hell2Modding's order (src/main.cpp:2795, 3228-3232, 3316, 3080, 3511): rom::init, mod root and
// file manager, general config, logger, then the Lua hooks. The Lua manager itself is created later, when the game
// loads "Main.lua" (hades_lua.hpp hook_in).
#include "hades2/hades_lua.hpp"
#include "lua_extensions/lua_manager_extension.hpp"
#include "lua_extensions/bindings/hades/audio.hpp"
#include "lua_extensions/bindings/tolk/tolk.hpp"
#include "discord/discord_presence.hpp"
#include "mod_state.h"
#include "overlay.h"
#include "version.h"

#include <ctime>
#include <unistd.h>

#ifndef H2_GIT_COMMIT
#define H2_GIT_COMMIT "unknown"
#endif

#include <config/config.hpp>
#include <file_manager/file_manager.hpp>
#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>
#include <lua/lua_manager.hpp>
#include <paths/paths.hpp>

#include <algorithm>
#include <map>

void h2_init_plugin_files(); // borrowed hades2/plugin_files.cpp
void h2_init_lovely();       // borrowed hades2/lovely.cpp
void h2_init_string_intern(); // borrowed hades2/string_intern.cpp
void h2_init_lua_error_hook(); // borrowed hades2/lua_errors.cpp
void h2_patch_pool_sizes();   // borrowed hades2/pool_sizes.cpp
void h2_init_fmod_event_hook(); // borrowed hades2/fmod_events.cpp
void h2_init_audio_memory();    // seams hell2pomegranate/audio_memory.cpp

namespace
{
	// Hell2Modding src/main.cpp:1566-1574: give Lua the system allocator instead of the game's fixed-size pool.
	void hook_sgg_ScriptManager_InitLua()
	{
		auto LuaMemoryPoolSize = big::hades2_symbol_to_address["sgg::ConfigOptions::LuaMemoryPoolSize"].as<int*>();
		if (LuaMemoryPoolSize)
		{
			*LuaMemoryPoolSize = 0;
			LOG(INFO) << "Setting LuaMemoryPoolSize to " << *LuaMemoryPoolSize << ", mods will hit the limit otherwise.";
		}
		else
		{
			LOG(ERROR) << "sgg::ConfigOptions::LuaMemoryPoolSize not found";
		}
		return big::g_hooking->get_original<hook_sgg_ScriptManager_InitLua>()();
	}
} // namespace

// Hell2Modding main.cpp:1491-1496: stop Discord presence (clearing the activity) when the game exits. Hell2Pomegranate: the
// game then exits normally (upstream calls TerminateProcess to speed it up).
static void hook_sgg_IrisApp_Exit(void* this_)
{
	big::discord::service().stop();
	big::g_hooking->get_original<hook_sgg_IrisApp_Exit>()(this_);
}

// ADR 0005: Windows-native mods (.asi/.dll/.exe) still load their Lua, as on Windows, with a warning that their
// native parts can't run on macOS.
static void warn_windows_native_mods()
{
	using namespace big;
	std::map<std::string, std::vector<std::string>> native_files; // mod folder -> files
	for (const char* root : {"plugins", "plugins_data"})
	{
		std::error_code ec;
		const auto base = g_file_manager.get_project_folder(root).get_path();
		for (std::filesystem::recursive_directory_iterator it(base, std::filesystem::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
		{
			if (!it->is_regular_file(ec))
			{
				continue;
			}
			auto ext = it->path().extension().string();
			std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
			if (ext != ".asi" && ext != ".dll" && ext != ".exe")
			{
				continue;
			}
			const auto relative = std::filesystem::relative(it->path(), base, ec);
			if (ec || relative.empty())
			{
				continue;
			}
			native_files[relative.begin()->string()].push_back(relative.filename().string());
		}
	}
	for (const auto& [mod, files] : native_files)
	{
		std::string list;
		for (size_t i = 0; i < files.size() && i < 3; i++)
		{
			list += (i ? ", " : "") + files[i];
		}
		if (files.size() > 3)
		{
			list += std::format(" and {} more", files.size() - 3);
		}
		LOG(WARNING) << mod << " includes Windows programs or libraries (" << list
		             << "). Those parts cannot run on macOS.";
	}
}

std::recursive_mutex& h2_lua_mutex()
{
	return big::lua_manager_extension::g_manager_mutex;
}

static time_t g_boot_start_unix = 0;

static void log_mod_state(const char* mods)
{
	h2_log_mod_state(getpid(), g_boot_start_unix ? g_boot_start_unix : time(nullptr), HELL2POMEGRANATE_VERSION, mods);
}

static void rom_boot()
{
	using namespace big;

	if (!rom::is_rom_enabled())
	{
		// Keep the old line for older log readers; the state line is authoritative for h2macmods.
		logf_("rom: disabled by rom_enabled (environment or argument)");
		log_mod_state("off");
		return;
	}

	// Lua API: Namespace
	// Name: rom
	rom::init("Hell2Modding", "Hades II", "rom"); // Loader identity: Hell2Modding to mods (ADR 0003)

	g_file_manager.init(paths::get_project_root_folder());
	paths::init_dump_file_path();
	config::init_general();

	static auto logger_instance = std::make_unique<logger>("hell2pomegranate", g_file_manager.get_project_file("./LogOutput.log"));

	// Hell2Modding src/main.cpp:3318-3324: join AsyncLogger's worker before static destruction. Without it the
	// singleton's joinable std::thread is destroyed at exit, which calls std::terminate (#17).
	static struct logger_cleanup
	{
		~logger_cleanup()
		{
			Logger::Destroy();
		}
	} g_logger_cleanup;
	// Hell2Modding main.cpp:3325-3326 logs the project name, then "Build v{} (Commit {})".
	LOG(INFO) << rom::g_project_name;
	LOGF(INFO, "Hell2Pomegranate {} (commit {}) - macOS loader for Hades II (Hell2Modding identity {})",
		HELL2POMEGRANATE_VERSION, H2_GIT_COMMIT, big::version::VERSION_NUMBER);
	Logger::FlushQueue();

	static hooking hooking_instance;
	logf_("rom: loading the symbol map");
	const auto init_lua = big::hades2_symbol_to_address["sgg::ScriptManager::InitLua"];
	logf_("rom: symbol map has %zu names; InitLua at %p", big::hades2_symbol_to_address.m_map.size(), (void*)init_lua);
	hooking::detour_hook_helper::add_queue<hook_sgg_ScriptManager_InitLua>("sgg::ScriptManager::InitLua", init_lua);
	big::hades::lua::init_hooks();
	h2_init_plugin_files(); // scan plugins_data for packages and queue the redirect (Hell2Modding main.cpp:3207, 3330)
	h2_init_lovely();       // lovely patch table and the luaL_loadbufferx hook (Hell2Modding main.cpp:2927, 3485)
	warn_windows_native_mods();
	h2_init_string_intern(); // larger HashGuid string tables (Hell2Modding main.cpp:2845-2876)
	h2_init_lua_error_hook(); // traceback on game script errors (Hell2Modding main.cpp)
	lua::hades::audio::init(); // custom voice banks (Hell2Modding main.cpp:3124)
	lua::tolk::init();         // text box and button hooks for rom.tolk (Hell2Modding main.cpp:2936-3038)
	if (auto exit = big::hades2_symbol_to_address["sgg::IrisApp::Exit"])
	{
		big::hooking::detour_hook_helper::add_queue<hook_sgg_IrisApp_Exit>("sgg::IrisApp::Exit", exit);
	}
	h2_patch_pool_sizes();     // bigger static vertex/index pools (Hell2Modding main.cpp:3226-3316)
	h2_init_fmod_event_hook(); // "event:{guid}" names FMOD accepts (Hell2Modding main.cpp:1747-1794)
	h2_init_audio_memory();    // FMOD on the system allocator instead of the game's fixed pool (Hell2Pomegranate)
	logf_("rom: installing hooks");
	g_hooking->enable();
	LOG(INFO) << "Lua hooks installed";
	Logger::FlushQueue();
}

// Runs from the dylib constructor (C), so no exception may escape it.
extern "C" void h2_rom_boot(void)
{
	g_boot_start_unix = time(nullptr);
	log_mod_state("unknown");
	try
	{
		rom_boot();
		// When mods were disabled, rom_boot already wrote mods=off. Otherwise boot finished with mods on.
		if (rom::is_rom_enabled())
		{
			log_mod_state("on");
		}
		// boot done alone must not mean mods are on; readers use the state line.
		logf_("rom: boot done");
	}
	catch (const std::exception& e)
	{
		logf_("rom: boot failed: %s", e.what());
		log_mod_state("failed");
	}
	catch (...)
	{
		logf_("rom: boot failed: unknown exception");
		log_mod_state("failed");
	}
	Logger::FlushQueue();
}

// ---- called by the overlay's frame build (src/core/frame.mm), main thread, under h2_lua_mutex() ----

void h2_rom_process_file_watcher_queue()
{
	if (big::g_lua_manager)
	{
		big::g_lua_manager->process_file_watcher_queue();
	}
}

void h2_rom_always_draw()
{
	if (big::g_lua_manager)
	{
		big::g_lua_manager->always_draw_independent_gui();
	}
}

void h2_rom_draw_menu_bar_callbacks()
{
	if (big::g_lua_manager)
	{
		big::g_lua_manager->draw_menu_bar_callbacks();
	}
}

void h2_rom_draw_independent_gui()
{
	if (big::g_lua_manager)
	{
		big::g_lua_manager->draw_independent_gui();
	}
}
