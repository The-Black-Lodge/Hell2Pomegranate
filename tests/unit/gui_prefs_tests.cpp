// The overlay preferences, the welcome window state, and the toggle key file. Drawing needs a live ImGui context and
// is tested in the game.
#include "test.hpp"

#include "file_manager/file_manager.hpp"
#include "hell2pomegranate/gui_prefs.hpp"
#include "input/hotkey.hpp"
#include "input/win32_keys.hpp"
#include "lua/bindings/imgui_window.hpp"

#include <fcntl.h>
#include <imgui_internal.h>
#include <unistd.h>

using namespace h2test;
namespace fs = std::filesystem;

TEST("GUI settings: read")
{
	const auto folder = new_folder("gui-read");

	auto missing = h2gui::read_prefs(folder / "missing.cfg");
	CHECK(missing.can_save);
	CHECK(missing.table.empty());

	write(folder / "good.cfg", "is_open_at_startup = true\nonboarded = false\nother = 3\n");
	auto good = h2gui::read_prefs(folder / "good.cfg");
	CHECK(good.can_save);
	CHECK(h2gui::get_bool(good.table, h2gui::k_open_at_startup, false) == true);
	CHECK(h2gui::get_bool(good.table, h2gui::k_onboarded, true) == false);
	CHECK(h2gui::get_bool(good.table, "other", true) == true); // not a boolean: the default
	CHECK(h2gui::get_bool(good.table, "nothing", false) == false);

	write(folder / "bad.cfg", "this is = = not toml [");
	auto bad = h2gui::read_prefs(folder / "bad.cfg");
	CHECK(!bad.can_save);
	CHECK(bad.table.empty());

	fs::create_symlink(folder / "good.cfg", folder / "link.cfg");
	CHECK(!h2gui::read_prefs(folder / "link.cfg").can_save);
	fs::create_directory(folder / "dir.cfg");
	CHECK(!h2gui::read_prefs(folder / "dir.cfg").can_save);
}

TEST("GUI settings: write does not follow links")
{
	const auto folder = new_folder("gui-write");
	toml::table table{{"onboarded", true}};

	CHECK(h2gui::write_prefs(folder / "new.cfg", table));
	CHECK(h2gui::get_bool(toml::parse_file((folder / "new.cfg").string()), "onboarded", false));

	write(folder / "target.txt", "keep");
	fs::create_symlink(folder / "target.txt", folder / "link.cfg");
	CHECK(!h2gui::write_prefs(folder / "link.cfg", table));
	CHECK(read(folder / "target.txt") == "keep");

	fs::create_directory(folder / "dir.cfg");
	CHECK(!h2gui::write_prefs(folder / "dir.cfg", table));
	CHECK(!h2gui::write_prefs(fs::path(), table));

	const auto kept = folder / "kept.cfg";
	write(kept, "old = true\n");
	const int fd = open(kept.c_str(), O_RDONLY);
	CHECK(fd >= 0);
	CHECK(h2gui::write_prefs(kept, table));
	CHECK(read(kept).find("onboarded") != std::string::npos);
	char old_text[32] = {};
	CHECK(read(fd, old_text, sizeof old_text - 1) > 0);
	CHECK(std::string(old_text).find("old") != std::string::npos);
	CHECK(close(fd) == 0);
}

TEST("GUI settings: toggle key checks")
{
	CHECK(h2gui::checked_toggle_key('K', VK_F10) == 'K');
	CHECK(h2gui::checked_toggle_key(VK_INSERT, VK_F10) == VK_INSERT);
	CHECK(h2gui::checked_toggle_key(0, VK_F10) == VK_F10);
	CHECK(h2gui::checked_toggle_key(VK_ESCAPE, VK_INSERT) == VK_INSERT);
}

static big::hotkey& gui_toggle()
{
	return *big::hotkey::hotkeys.at("gui_toggle");
}

TEST("GUI settings: first start shows the welcome window once")
{
	const auto root = new_folder("gui-first-start");
	big::g_file_manager.init(root);
	const auto config = big::g_file_manager.get_project_folder("config").get_path();

	h2gui::init(config, root / "imgui.ini");
	big::hotkey::init_hotkeys();
	CHECK(h2gui::ready());
	CHECK(!h2gui::onboarded());
	CHECK(!h2gui::open_at_startup());
	CHECK(h2gui::toggle_key() == VK_F10);
	// Both files are made with the defaults.
	CHECK(read(config / "Hell2Pomegranate-GUI.cfg").find("onboarded = false") != std::string::npos);
	CHECK(read(config / "Hell2Pomegranate-Hotkeys.cfg").find("gui_toggle = 'VK_F10'") != std::string::npos);

	h2gui::set_onboarded();
	CHECK(h2gui::onboarded());
	CHECK(read(config / "Hell2Pomegranate-GUI.cfg").find("onboarded = true") != std::string::npos);

	// The next start reads the saved values.
	h2gui::init(config, root / "imgui.ini");
	big::hotkey::init_hotkeys();
	CHECK(h2gui::onboarded());
}

TEST("GUI settings: saved key and startup option")
{
	const auto root = new_folder("gui-saved");
	big::g_file_manager.init(root);
	const auto config = big::g_file_manager.get_project_folder("config").get_path();
	write(config / "Hell2Pomegranate-GUI.cfg", "is_open_at_startup = true\nonboarded = true\nkeep = 'me'\n");
	write(config / "Hell2Pomegranate-Hotkeys.cfg", "gui_toggle = 'VK_INSERT'\n");

	h2gui::init(config, root / "imgui.ini");
	big::hotkey::init_hotkeys();
	CHECK(h2gui::open_at_startup());
	CHECK(h2gui::onboarded());
	CHECK(h2gui::toggle_key() == VK_INSERT);
	CHECK(read(config / "Hell2Pomegranate-GUI.cfg").find("keep = 'me'") != std::string::npos);
}

TEST("GUI settings: an empty key or Escape gets the last key again")
{
	const auto root = new_folder("gui-key-fix");
	big::g_file_manager.init(root);
	const auto config = big::g_file_manager.get_project_folder("config").get_path();
	write(config / "Hell2Pomegranate-Hotkeys.cfg", "gui_toggle = 'VK_INSERT'\n");
	h2gui::init(config, root / "imgui.ini");
	big::hotkey::init_hotkeys();
	h2gui::end_frame();

	gui_toggle().set_vk_value('K');
	h2gui::end_frame();
	CHECK(h2gui::toggle_key() == 'K');

	gui_toggle().set_vk_value(VK_ESCAPE);
	h2gui::end_frame();
	CHECK(h2gui::toggle_key() == 'K');

	gui_toggle().set_vk_value(0);
	h2gui::end_frame();
	CHECK(h2gui::toggle_key() == 'K');
	CHECK(read(config / "Hell2Pomegranate-Hotkeys.cfg").find("gui_toggle = 'K'") != std::string::npos);
}

TEST("GUI settings: files that cannot be read are kept")
{
	const auto root = new_folder("gui-bad-files");
	big::g_file_manager.init(root);
	const auto config = big::g_file_manager.get_project_folder("config").get_path();
	const std::string bad = "this is = = not toml [";
	write(config / "Hell2Pomegranate-GUI.cfg", bad);
	write(config / "Hell2Pomegranate-Hotkeys.cfg", bad);

	h2gui::init(config, root / "imgui.ini");
	big::hotkey::init_hotkeys();
	CHECK(!h2gui::onboarded()); // the defaults
	CHECK(h2gui::toggle_key() == VK_F10);

	h2gui::set_onboarded();
	gui_toggle().set_vk_value('K');
	big::hotkey::save_hotkeys_if_needed();
	CHECK(h2gui::toggle_key() == 'K'); // works until the game closes
	CHECK(read(config / "Hell2Pomegranate-GUI.cfg") == bad);
	CHECK(read(config / "Hell2Pomegranate-Hotkeys.cfg") == bad);
}

TEST("GUI settings: linked files are not replaced")
{
	const auto root = new_folder("gui-links");
	const auto outside = new_folder("gui-links-outside");
	big::g_file_manager.init(root);
	const auto config = big::g_file_manager.get_project_folder("config").get_path();
	write(outside / "gui.txt", "onboarded = false\n");
	write(outside / "keys.txt", "gui_toggle = 'VK_F10'\n");
	fs::create_symlink(outside / "gui.txt", config / "Hell2Pomegranate-GUI.cfg");
	fs::create_symlink(outside / "keys.txt", config / "Hell2Pomegranate-Hotkeys.cfg");

	h2gui::init(config, root / "imgui.ini");
	big::hotkey::init_hotkeys();
	h2gui::set_onboarded();
	gui_toggle().set_vk_value('K');
	big::hotkey::save_hotkeys_if_needed();
	CHECK(read(outside / "gui.txt") == "onboarded = false\n");
	CHECK(read(outside / "keys.txt") == "gui_toggle = 'VK_F10'\n");
	CHECK(fs::is_symlink(config / "Hell2Pomegranate-GUI.cfg"));
	CHECK(fs::is_symlink(config / "Hell2Pomegranate-Hotkeys.cfg"));
}

TEST("GUI input: what the game and mod keybinds get")
{
	using h2gui::event_kind;
	const auto route = [](event_kind kind, bool open, bool want_mouse, bool want_keyboard, bool let_through)
	{
		const auto r = h2gui::route_event(kind, open, want_mouse, want_keyboard, let_through);
		return std::pair{r.hide_from_game, r.mod_key_callback};
	};
	const std::vector<event_kind> all = {event_kind::key_down, event_kind::key_up, event_kind::button_down,
	                                     event_kind::button_up, event_kind::wheel, event_kind::text, event_kind::other};

	// Closed: the game gets everything, whatever the other values are.
	for (const auto kind : all)
	{
		for (const bool want : {false, true})
		{
			for (const bool let_through : {false, true})
			{
				CHECK(!route(kind, false, want, want, let_through).first);
			}
		}
	}
	CHECK(route(event_kind::key_down, false, false, false, false).second);

	// Open, option off (the default): presses, clicks, wheel and text are held back. Mod keybinds still fire.
	CHECK(route(event_kind::key_down, true, false, false, false) == std::pair(true, true));
	CHECK(route(event_kind::button_down, true, false, false, false) == std::pair(true, false));
	CHECK(route(event_kind::wheel, true, false, false, false).first);
	CHECK(route(event_kind::text, true, false, false, false).first);

	// Open, option on: the game gets what ImGui does not use.
	CHECK(route(event_kind::key_down, true, false, false, true) == std::pair(false, true));
	CHECK(!route(event_kind::button_down, true, false, false, true).first);
	CHECK(!route(event_kind::wheel, true, false, false, true).first);

	// An ImGui window uses it: never the game or mod keybinds, with the option on or off.
	for (const bool let_through : {false, true})
	{
		CHECK(route(event_kind::key_down, true, false, true, let_through) == std::pair(true, false));
		CHECK(route(event_kind::text, true, false, true, let_through).first);
		CHECK(route(event_kind::button_down, true, true, false, let_through).first);
		CHECK(route(event_kind::wheel, true, true, false, let_through).first);
		// Keyboard focus does not hold back clicks, and mouse focus does not hold back keys.
		CHECK(route(event_kind::button_down, true, false, true, true) == std::pair(false, false));
		CHECK(route(event_kind::key_down, true, true, false, true) == std::pair(false, true));
	}

	// Releases, motion and window events always reach the game, so no key or button stays down in the game.
	for (const auto kind : {event_kind::key_up, event_kind::button_up, event_kind::other})
	{
		CHECK(route(kind, true, true, true, false) == std::pair(false, false));
	}
}

TEST("Mod window states: a linked file is not replaced")
{
	const auto root    = new_folder("windows-link");
	const auto outside = new_folder("windows-link-outside");
	big::g_file_manager.init(root);
	const auto config   = big::g_file_manager.get_project_folder("config").get_path();
	const auto saved    = rom::g_project_name;
	rom::g_project_name = "Hell2Modding";
	const auto file     = config / "Hell2Modding-Hell2Modding-Windows.cfg";

	lua::window::is_open.clear();
	lua::window::is_open["Mod-A"]["Settings"] = true;
	lua::window::serialize();
	CHECK(read(file).find("Settings = true") != std::string::npos);

	fs::rename(file, outside / "windows.txt");
	fs::create_symlink(outside / "windows.txt", file);
	lua::window::is_open["Mod-A"]["Settings"] = false;
	lua::window::serialize();
	CHECK(read(outside / "windows.txt").find("Settings = true") != std::string::npos);
	CHECK(fs::is_symlink(file));

	lua::window::is_open.clear();
	rom::g_project_name = saved;
}

TEST("GUI settings: the input option is saved")
{
	const auto root = new_folder("gui-let-through");
	big::g_file_manager.init(root);
	const auto config = big::g_file_manager.get_project_folder("config").get_path();
	h2gui::init(config, root / "imgui.ini");
	CHECK(!h2gui::let_input_through());
	h2gui::set_let_input_through(true);
	CHECK(read(config / "Hell2Pomegranate-GUI.cfg").find("let_game_input_go_through_gui_layer = true") != std::string::npos);
	h2gui::init(config, root / "imgui.ini");
	CHECK(h2gui::let_input_through());
}

TEST("GUI settings: text files")
{
	const auto folder = new_folder("gui-text");
	std::string text;
	CHECK(!h2gui::read_text_file(folder / "missing.ini", text));
	CHECK(h2gui::write_text_file(folder / "a.ini", "one"));
	CHECK(h2gui::read_text_file(folder / "a.ini", text) && text == "one");
	CHECK(h2gui::write_text_file(folder / "a.ini", "two"));
	CHECK(read(folder / "a.ini") == "two");

	write(folder / "target.txt", "keep");
	fs::create_symlink(folder / "target.txt", folder / "link.ini");
	CHECK(!h2gui::read_text_file(folder / "link.ini", text));
	CHECK(!h2gui::write_text_file(folder / "link.ini", "new"));
	CHECK(read(folder / "target.txt") == "keep");
	fs::create_directory(folder / "dir.ini");
	CHECK(!h2gui::write_text_file(folder / "dir.ini", "new"));
	CHECK(!h2gui::write_text_file(fs::path(), "new"));
}

// imgui.ini with a real ImGui context, without frames.
static void with_imgui(const std::function<void()>& run)
{
	ImGuiContext* context = ImGui::CreateContext();
	ImGui::GetIO().IniFilename = nullptr;
	run();
	ImGui::DestroyContext(context);
}

TEST("GUI settings: window places are loaded and saved")
{
	const auto root = new_folder("gui-imgui-ini");
	big::g_file_manager.init(root);
	const auto config = big::g_file_manager.get_project_folder("config").get_path();
	const auto ini    = root / "imgui.ini";
	write(ini, "[Window][Damage Meter]\nPos=123,45\nSize=300,200\nCollapsed=0\n\n");
	h2gui::init(config, ini);

	with_imgui([&]
	{
		h2gui::load_imgui_ini();
		ImGuiWindowSettings* settings = ImGui::FindWindowSettingsByID(ImHashStr("Damage Meter"));
		CHECK(settings != nullptr);
		CHECK(settings && settings->Pos.x == 123 && settings->Pos.y == 45);

		// Nothing is written until ImGui asks.
		write(ini, "old");
		h2gui::save_imgui_ini_if_needed();
		CHECK(read(ini) == "old");

		ImGui::GetIO().WantSaveIniSettings = true;
		h2gui::save_imgui_ini_if_needed();
		CHECK(read(ini).find("[Window][Damage Meter]") != std::string::npos);
		CHECK(read(ini).find("Pos=123,45") != std::string::npos);
		CHECK(!ImGui::GetIO().WantSaveIniSettings);
	});
}

TEST("GUI settings: a linked imgui.ini is kept")
{
	const auto root    = new_folder("gui-imgui-link");
	const auto outside = new_folder("gui-imgui-link-outside");
	big::g_file_manager.init(root);
	const auto config = big::g_file_manager.get_project_folder("config").get_path();
	write(outside / "imgui.txt", "[Window][A]\nPos=1,2\n");
	fs::create_symlink(outside / "imgui.txt", root / "imgui.ini");
	h2gui::init(config, root / "imgui.ini");

	with_imgui([&]
	{
		h2gui::load_imgui_ini();
		CHECK(ImGui::FindWindowSettingsByID(ImHashStr("A")) == nullptr);
		ImGui::GetIO().WantSaveIniSettings = true;
		h2gui::save_imgui_ini_if_needed();
	});
	CHECK(read(outside / "imgui.txt") == "[Window][A]\nPos=1,2\n");
	CHECK(fs::is_symlink(root / "imgui.ini"));
}
