// Glue between Hell2Pomegranate's core (proxy loader, overlay) and the borrowed ReturnOfModdingBase / Hell2Modding Lua layer
// (ADR 0003). Compiled with the borrowed code's settings (prelude, include paths), so it can use their headers.
//
// Startup follows Hell2Modding's order (src/main.cpp:2795, 3228-3232, 3316, 3080, 3511): rom::init, mod root and
// file manager, general config, logger, then the Lua hooks. The Lua manager itself is created later, when the game
// loads "Main.lua" (hades_lua.hpp hook_in).
#include "hades2/hades_lua.hpp"
#include "lua_extensions/lua_manager_extension.hpp"
#include "lua_extensions/lua_module_ext.hpp"
#include "lua_extensions/bindings/hades/audio.hpp"
#include "lua_extensions/bindings/hades/extent.hpp"
#include "lua_extensions/bindings/hades/inputs.hpp"
#include "toml_v2/config_file.hpp"
#include "lua_extensions/bindings/tolk/tolk.hpp"
#include "discord/discord_presence.hpp"
#include "hell2pomegranate/extent_filter.hpp" // Debug Draw filters and colours (#121)
#include "hell2pomegranate/gui_prefs.hpp"
#include "input/hotkey.hpp"
#include "crash_report.h"
#include "console.h"
#include "game_build.h"
#include "game_reports.h"
#include "home.h"
#include "mod_state.h"
#include "overlay.h"
#include "version.h"

#include <cstdlib>
#include <cstring>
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

#include <hell2pomegranate/dev_mode.hpp> // Hell2Pomegranate: dev mode config settings (#107)
#include <hell2pomegranate/dev_mode_status.hpp> // Hell2Pomegranate: the dev mode overlay status (#111)
#include <hell2pomegranate/local_mods.hpp>      // Hell2Pomegranate: is_local_mod (#111)

#include <algorithm>
#include <map>

void h2_init_plugin_files(); // borrowed hades2/plugin_files.cpp
void h2_init_lovely();       // borrowed hades2/lovely.cpp
void h2_init_string_intern(); // borrowed hades2/string_intern.cpp
void h2_init_lua_error_hook(); // borrowed hades2/lua_errors.cpp
void h2_patch_pool_sizes();   // borrowed hades2/pool_sizes.cpp
void h2_patch_thread_frame_allocator(); // borrowed hades2/thread_frame_allocator.cpp
void h2_init_text_buffers();   // borrowed hades2/text_buffers.cpp
void h2_init_fmod_event_hook(); // borrowed hades2/fmod_events.cpp
void h2_init_obstacle_guard();   // borrowed hades2/obstacle_guard.cpp
void h2_init_bink_rendering();   // borrowed hades2/bink_rendering.cpp
void h2_init_sprite_outline();   // borrowed hades2/sprite_outline.cpp
void h2_init_audio_memory();    // seams hell2pomegranate/audio_memory.cpp
void h2_init_game_overrides();  // seams hell2pomegranate/game_overrides.cpp
void h2_patch_sort_score_stack(); // seams hell2pomegranate/sort_score_stack.cpp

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
static int g_final_state = 0;

static void log_mod_state(const char* mods, const char* reason)
{
	const char* hook = nullptr;
	if (mods && std::strcmp(mods, "on") == 0 && h2_failed_required_hook())
	{
		mods = "failed";
	}
	if (mods && std::strcmp(mods, "failed") == 0)
	{
		hook = h2_failed_required_hook();
		reason = nullptr;
	}
	h2_log_mod_state(getpid(), g_boot_start_unix ? g_boot_start_unix : time(nullptr), HELL2POMEGRANATE_VERSION, mods, hook, reason);
	if (hook)
	{
		logf_("rom: required hook failed: %s", hook);
	}
	if (mods && std::strcmp(mods, "unknown") != 0)
	{
		g_final_state = 1;
	}
}

// ADR 0008: with mods on, the game sends no reports to Supergiant. The game calls +[Backtrace init] from
// sgg::StartApp, after main() starts, so this boot step is early enough.
static id no_backtrace_init(id self, SEL)
{
	return self;
}

static void no_bug_reporter(id, SEL)
{
	logf_("rom: the game bug reporter is off because mods are on (ADR 0008)");
}

static void stop_game_reports()
{
	const int crash = h2_replace_own_method("Backtrace", 1, "init", (IMP)no_backtrace_init);
	const int bugs  = h2_replace_own_method("AppDelegate", 0, "launchBugReporter", (IMP)no_bug_reporter);
	logf_("rom: game crash reports and metrics to Supergiant: %s. Bug reporter: %s.",
	      crash ? "off" : "NOT STOPPED (+[Backtrace init] not found)",
	      bugs ? "off" : "NOT STOPPED (-[AppDelegate launchBugReporter] not found)");
}

static void rom_boot()
{
	using namespace big;

	if (!rom::is_rom_enabled())
	{
		// Keep the old line for older log readers; the state line is authoritative for h2macmods.
		logf_("rom: disabled by rom_enabled (environment or argument)");
		log_mod_state("off", nullptr);
		return;
	}

	stop_game_reports();

	// ADR 0007: an untested game build only gets a warning. Mods stay on.
	char* game_version = h2_copy_game_short_version();
	if (!h2_game_build_is_tested(game_version))
	{
		logf_("rom: game build %s is not tested. Mods stay on. Report problems with this build.",
		      game_version ? game_version : "unknown");
	}
	free(game_version);

	// Lua API: Namespace
	// Name: rom
	rom::init("Hell2Modding", "Hades II", "rom"); // Loader identity: Hell2Modding to mods (ADR 0003)

	g_file_manager.init(paths::get_project_root_folder());
	paths::init_dump_file_path();
	config::init_general();
	h2_dev_mode::init(); // Hell2Pomegranate: binds the [Developer] settings (#107, #139); right after the general config

	static auto logger_instance = std::make_unique<logger>("hell2pomegranate", g_file_manager.get_project_file("./LogOutput.log"));
	// The mod folder can be moved with rom_modding_root_folder, so use the real one now (#81).
	h2_crash_set_folders(paths::get_project_root_folder().c_str(), nullptr);
	h2_crash_set_logs(g_file_manager.get_project_file("./LogOutput.log").get_path().c_str(), nullptr);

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
	LOG(INFO) << "Crash reports go in " << paths::get_project_root_folder().string() << " (crash-*.txt)";
	Logger::FlushQueue();

	static hooking hooking_instance;
	logf_("rom: loading the symbol map");
	const auto init_lua = big::hades2_symbol_to_address["sgg::ScriptManager::InitLua"];
	logf_("rom: symbol map has %zu names; InitLua at %p", big::hades2_symbol_to_address.m_map.size(), (void*)init_lua);
	if (!init_lua)
	{
		logf_("rom: InitLua was not found");
		h2_note_required_hook("InitLua", 0);
	}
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
	h2_patch_thread_frame_allocator(); // 20 MB thread frame allocators (Hell2Modding main.cpp:3084-3106)
	h2_init_text_buffers();    // 56 MB text buffers (Hell2Modding main.cpp:622-700)
	h2_init_fmod_event_hook(); // "event:{guid}" names FMOD accepts (Hell2Modding main.cpp:1747-1794)
	h2_init_obstacle_guard();  // obstacles with no animation (Hell2Modding main.cpp:2318-2326, 3185-3193)
	h2_patch_sort_score_stack(); // space for 880 attached obstacles in UpdateSortScore (Hell2Pomegranate, #86)
	h2_init_bink_rendering();  // flashes and outlines on Bink animations (Hell2Modding hades2/hooks.hpp:32)
	h2_init_sprite_outline();  // outline requests for things that are not 3D models (Hell2Modding hades2/hooks.hpp:31)
	h2_init_audio_memory();    // FMOD on the system allocator instead of the game's fixed pool (Hell2Pomegranate)
	h2_init_game_overrides();  // debug keys on, and V-Sync off while the overlay is open (Hell2Pomegranate)
	// Overlay preferences, then the hotkeys file (Hell2Modding main.cpp:3506 gui::init_pref, 3516 init_hotkeys).
	// gui_prefs makes the gui_toggle hotkey, so it must come first.
	h2gui::init(g_file_manager.get_project_folder("config").get_path(), g_file_manager.get_project_file("./imgui.ini").get_path());
	lua::hades::inputs::let_game_input_go_through_gui_layer = h2gui::let_input_through();
	hotkey::init_hotkeys();
	logf_("rom: installing hooks");
	g_hooking->enable();
	LOG(INFO) << "Lua hooks installed";
	Logger::FlushQueue();
}

// Runs from the dylib constructor (C), so no exception may escape it.
extern "C" void h2_rom_boot(void)
{
	g_boot_start_unix = time(nullptr);
	log_mod_state("unknown", nullptr);
	try
	{
		rom_boot();
		// When mods were disabled, rom_boot already wrote mods=off.
		if (rom::is_rom_enabled() && !g_final_state)
		{
			log_mod_state("on", nullptr);
		}
		// boot done alone must not mean mods are on; readers use the state line.
		logf_("rom: boot done");
	}
	catch (const std::exception& e)
	{
		logf_("rom: boot failed: %s", e.what());
		log_mod_state("failed", nullptr);
	}
	catch (...)
	{
		logf_("rom: boot failed: unknown exception");
		log_mod_state("failed", nullptr);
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

void h2_rom_draw_windows_menu()
{
	if (big::g_lua_manager)
	{
		big::g_lua_manager->draw_windows_menu();
	}
}

// Hell2Modding's Config, Keybinds and Debug Draw menus (src/gui/gui.cpp:292-437). Main thread, under h2_lua_mutex().

void h2_rom_draw_config_menu()
{
	toml_v2::config_file::imgui_config_file();
}

// The key name as it is printed on a Mac keyboard. The game's names come from Windows key names, so "D1" is the 1 key.
// Hell2Pomegranate: display only. Matching still uses the game's name.
static std::string mac_key_label(const std::string& keybind)
{
	static const std::map<std::string, std::string> labels = {
	    {"D0", "0"},        {"D1", "1"},        {"D2", "2"},       {"D3", "3"},          {"D4", "4"},
	    {"D5", "5"},        {"D6", "6"},        {"D7", "7"},       {"D8", "8"},          {"D9", "9"},
	    {"OemMinus", "-"},  {"OemPeriod", "."}, {"OemComma", ","}, {"OemQuotes", "'"},
	};
	std::string out;
	size_t start = 0;
	while (start <= keybind.size())
	{
		size_t end = keybind.find(' ', start);
		if (end == std::string::npos)
		{
			end = keybind.size();
		}
		std::string word = keybind.substr(start, end - start);
		auto it          = labels.find(word);
		out += it != labels.end() ? it->second : word;
		if (end < keybind.size())
		{
			out += ' ';
		}
		start = end + 1;
	}
	return out;
}

// One keybind's callbacks: a header with the key and count, then one line per callback that matches the filter.
static void draw_keybind_callbacks(const std::vector<lua::hades::inputs::keybind_callback>& cbs, const std::string& filter, const std::string& keybind, bool show_count)
{
	if (cbs.empty())
	{
		return;
	}
	auto matches = [&](const lua::hades::inputs::keybind_callback& cb)
	{
		return filter.empty() || cb.name.find(filter) != std::string::npos || keybind.find(filter) != std::string::npos;
	};

	bool any_match = false;
	for (const auto& cb : cbs)
	{
		if (matches(cb))
		{
			any_match = true;
			break;
		}
	}
	if (!any_match)
	{
		return;
	}

	if (show_count)
	{
		ImGui::Text("%s (%llu)", mac_key_label(keybind).c_str(), (unsigned long long)cbs.size());
	}
	else
	{
		ImGui::Text("%s", mac_key_label(keybind).c_str());
	}
	for (const auto& cb : cbs)
	{
		if (matches(cb))
		{
			ImGui::Text("%s", cb.name.c_str());
		}
	}
	ImGui::Separator();
}

void h2_rom_draw_keybinds_menu()
{
	// Hell2Pomegranate: the callback count after each key is off by default. The callback names always show.
	static bool show_count = false;
	ImGui::Checkbox("Show Callback Count", &show_count);

	ImGui::Checkbox("Enable Vanilla Debug Keybinds", &lua::hades::inputs::enable_vanilla_debug_keybinds);

	static std::string filter_keybind_text;
	ImGui::InputText("Filter", &filter_keybind_text);

	if (ImGui::TreeNode(lua::hades::inputs::enable_vanilla_debug_keybinds ? "Vanilla" : "Vanilla (Disabled)"))
	{
		for (const auto& [keybind, cbs] : lua::hades::inputs::vanilla_key_callbacks)
		{
			draw_keybind_callbacks(cbs, filter_keybind_text, keybind, show_count);
		}
		ImGui::TreePop();
	}

	if (!big::g_lua_manager)
	{
		return;
	}
	for (const auto& mod_ : big::g_lua_manager->m_modules)
	{
		auto mod = (big::lua_module_ext*)mod_.get();
		if (mod->m_data_ext.m_keybinds.size() && ImGui::TreeNode(mod->guid().c_str()))
		{
			for (const auto& [keybind, cbs] : mod->m_data_ext.m_keybinds)
			{
				draw_keybind_callbacks(cbs, filter_keybind_text, keybind, show_count);
			}
			ImGui::TreePop();
		}
	}
}

namespace
{
	// Hell2Modding gui.cpp:380-437: a colour picker on the same line as its checkbox.
	void debug_draw_color(const char* id, unsigned int& color)
	{
		float rgb[3];
		h2_extent::sgg_color_to_imgui(color, rgb);
		ImGui::SameLine();
		if (ImGui::ColorEdit3(id, rgb, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel))
		{
			color = h2_extent::imgui_to_sgg_color(rgb, color);
		}
	}
} // namespace

void h2_rom_draw_debug_draw_menu()
{
	namespace extent = lua::hades::extent;
	if (ImGui::Checkbox("Draw Extents", &extent::g_draw_extents))
	{
		extent::set_internal_debugdraw_config();
	}
	if (ImGui::IsItemHovered())
	{
		// Hell2Pomegranate: the Mac build draws the game's own extents (#121). The colours, the coloured outlines,
		// the unit AI lines and the blast circles are not ported.
		ImGui::SetTooltip("Draws the collision shapes of game objects. The colours and the unit AI lines are not on Mac yet.");
	}

	ImGui::Checkbox("Draw Obstacle Extents", &extent::g_draw_obstacle_extents);
	debug_draw_color("Obstacle extent color", extent::thing_color);

	ImGui::Checkbox("Draw Projectile Extents", &extent::g_draw_projectile_extents);
	debug_draw_color("Projectile polygonal extent color", extent::projectile_polygon_color);
	debug_draw_color("Projectile elliptical extent color", extent::projectile_ellipse_color);

	ImGui::Checkbox("Draw Unit Extents", &extent::g_draw_unit_extents);
	debug_draw_color("Unit extent color", extent::unit_color);

	ImGui::Checkbox("Draw Unit AI Extents", &extent::g_draw_unit_ai_extent);
	debug_draw_color("Unit AI target vector color", extent::unit_ai_vector_color);
	debug_draw_color("Unit AI target marker color", extent::unit_ai_target_color);
}

// Hell2Pomegranate: the dev mode overlay (#111). The DEV MODE menu sits at the right end of the main menu bar,
// so it does not mix with the game and mod menus on the left. Main thread, under h2_lua_mutex(). Nothing draws
// when dev mode is off and no local mod is loaded, so a normal game never sees this menu.
void h2_rom_draw_dev_mode_menu()
{
	if (!big::g_lua_manager)
	{
		return;
	}

	// Collect the local mods under the module lock, then draw text only: the lock must not span the ImGui calls.
	std::vector<std::pair<std::string, std::string>> local_mods; // guid and the replaced installed version, if any
	{
		std::scoped_lock guard(big::g_lua_manager->m_module_lock);
		for (const auto& mod : big::g_lua_manager->m_modules)
		{
			const auto& info = mod->info();
			if (h2_local_mods::is_local_mod(info))
			{
				local_mods.emplace_back(info.m_guid, info.m_replaced_version);
			}
		}
	}

	// Hell2Pomegranate: dev mode overlay (#111). h2_dev_mode::enabled() reads the config file on each call, so the
	// user can set Enabled = false while the game runs, but the local mods stay loaded until the restart. The menu
	// shows while dev mode is on or while a local mod is loaded, so it stays and still tells the user to restart.
	if (!h2_dev_mode::enabled() && local_mods.empty())
	{
		return;
	}

	const auto status = h2_dev_mode_status::take_snapshot();

	// The amber title at the right end of the bar. The style pops before the items draw, so the menu text keeps
	// its normal color. The width comes from the label text and the style padding, not a fixed number.
	const float title_width = ImGui::CalcTextSize("DEV MODE").x + ImGui::GetStyle().FramePadding.x * 2.0f;
	ImGui::SameLine(ImGui::GetWindowWidth() - title_width - ImGui::GetStyle().WindowPadding.x);
	ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.0f, 1.0f));
	const bool opened = ImGui::BeginMenu("DEV MODE");
	ImGui::PopStyleColor();

	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("Dev mode is on. Local mods load from your project folders.");
	}

	if (!opened)
	{
		return;
	}

	if (local_mods.empty())
	{
		ImGui::Text("No local mods");
	}
	else if (local_mods.size() == 1)
	{
		ImGui::Text("1 local mod");
	}
	else
	{
		ImGui::Text("%zu local mods", local_mods.size());
	}
	for (const auto& [guid, replaced] : local_mods)
	{
		if (replaced.empty())
		{
			ImGui::Text("%s", guid.c_str());
		}
		else
		{
			ImGui::Text("%s (replaces %s)", guid.c_str(), replaced.c_str());
		}
	}

	ImGui::Separator();

	if (status.has_reload)
	{
		ImGui::Text("Last reload: %s %s", status.last_reload_guid.c_str(), h2_dev_mode_status::time_text(status.last_reload_time).c_str());
	}
	else
	{
		ImGui::Text("Last reload: none");
	}

	if (status.has_rebuild)
	{
		ImGui::Text("Last patch rebuild: %s", h2_dev_mode_status::time_text(status.last_rebuild_time).c_str());
	}
	else
	{
		ImGui::Text("Last patch rebuild: none");
	}

	if (status.problems.empty())
	{
		ImGui::Text("Watch problem: none");
	}
	else
	{
		// The same red the mod menus use for error counts; red wins over the amber title. One line for each mod
		// with a problem, so a mod that recovers does not hide the problem of another mod. The map walks the
		// guids in order, so the lines are stable.
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.0f, 0.0f, 1.0f));
		for (const auto& [guid, problem] : status.problems)
		{
			ImGui::Text("Watch problem: %s: %s", guid.c_str(), problem.c_str());
		}
		ImGui::PopStyleColor();
	}

	ImGui::Separator();

	ImGui::Text("To turn off dev mode, set Enabled = false in the [Developer] section of config/Hell2Pomegranate-General.cfg and restart the game.");

	ImGui::EndMenu();
}

void h2_rom_draw_independent_gui()
{
	if (big::g_lua_manager)
	{
		big::g_lua_manager->draw_independent_gui();
	}
}

// ---- overlay preferences (src/seams/hell2pomegranate/gui_prefs.cpp), main thread ----

bool h2_gui_open_at_startup()
{
	return h2gui::open_at_startup();
}

bool h2_gui_onboarded()
{
	return h2gui::onboarded();
}

int h2_gui_toggle_vk()
{
	return h2gui::toggle_key();
}

void h2_gui_draw_menu()
{
	h2gui::draw_gui_menu();
	// Hell2Modding gui.cpp:280. Hell2Modding does not save it; Hell2Pomegranate does. Mods can also set it with
	// rom.inputs.let_game_input_go_through_gui_layer.
	if (ImGui::Checkbox("Let game input go through the GUI", &lua::hades::inputs::let_game_input_go_through_gui_layer))
	{
		h2gui::set_let_input_through(lua::hades::inputs::let_game_input_go_through_gui_layer); // Hell2Pomegranate: saved
	}
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("If this is off, the game does not get key presses or clicks while the GUI is open.");
	}
}

bool h2_gui_let_input_through()
{
	return lua::hades::inputs::let_game_input_go_through_gui_layer;
}

// The input.mm event filter: whether the game gets the event, and whether mod keybinds see it.
void h2_gui_route_event(int kind, bool open, bool want_mouse, bool want_keyboard, bool* hide, bool* mod_callback)
{
	const auto route = h2gui::route_event(static_cast<h2gui::event_kind>(kind), open, want_mouse, want_keyboard,
	                                      lua::hades::inputs::let_game_input_go_through_gui_layer);
	*hide         = route.hide_from_game;
	*mod_callback = route.mod_key_callback;
}

void h2_gui_draw_onboarding()
{
	h2gui::draw_onboarding();
}

void h2_gui_end_frame()
{
	h2gui::end_frame();
	h2gui::save_imgui_ini_if_needed();
}

void h2_gui_load_imgui_ini()
{
	h2gui::load_imgui_ini();
}
