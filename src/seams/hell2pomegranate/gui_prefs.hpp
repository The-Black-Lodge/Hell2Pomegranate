// Hell2Pomegranate: the overlay preferences and its welcome window. Modeled on Hell2Modding src/gui/gui.cpp
// (init_pref and save_pref at 660-745, the onboarding popup at 216-258, the "GUI" menu at 264-279) and the
// gui_toggle hotkey in src/gui/gui.hpp:7.
//
// Divergences from Hell2Modding:
//   - The default toggle key is F10, because most Mac keyboards have no Insert key.
//   - The file is "Hell2Pomegranate-GUI.cfg" (ADR 0003: file names people see say Hell2Pomegranate).
//   - A file that cannot be read is not deleted or replaced. The defaults are used, and changes are not saved.
//   - Escape cannot be the toggle key, because the game uses it for its pause menu. An empty key gets the
//     previous key again.
#pragma once

#include <cstdint>
#include <filesystem>
#include <toml.hpp>

namespace h2gui
{
	inline constexpr const char* k_file_name = "Hell2Pomegranate-GUI.cfg";
	inline constexpr const char* k_open_at_startup = "is_open_at_startup"; // Hell2Modding's key names
	inline constexpr const char* k_onboarded = "onboarded";
	inline constexpr const char* k_let_input_through = "let_game_input_go_through_gui_layer"; // Hell2Pomegranate: saved
	inline constexpr const char* k_imgui_ini_name = "imgui.ini"; // window places and sizes (Hell2Modding renderer.cpp:943)

	// The contents of the preferences file.
	struct prefs_file
	{
		toml::table table;
		bool can_save = true; // false if the file is there but could not be read
	};

	// Reads the file. A missing file gives an empty table that can be saved.
	prefs_file read_prefs(const std::filesystem::path& path);
	// Saves the table. Returns false and changes nothing if the path is a link or not a regular file.
	bool write_prefs(const std::filesystem::path& path, const toml::table& table);
	// The boolean with this name, or the default if it is missing or not a boolean.
	bool get_bool(const toml::table& table, const char* name, bool default_value);

	// Reads a text file that is a regular file and not a link. False if it is missing or cannot be read.
	bool read_text_file(const std::filesystem::path& path, std::string& text);
	// Replaces a text file. Returns false and changes nothing if the path is a link or not a regular file.
	bool write_text_file(const std::filesystem::path& path, const std::string& text);

	// The toggle key to keep after the key box gives a new value. 0 (no key) and Escape give the previous key.
	uint8_t checked_toggle_key(uint8_t new_key, uint8_t previous_key);

	// What happens to one SDL event while frames are built. Hell2Modding has "Let Game Input Go Through Gui Layer"
	// (gui.cpp:280). When it is off, the GUI is open, and Hell2Modding skips sgg::Player::HandleInput (main.cpp:1498).
	// That function is inlined on Mac, so Hell2Pomegranate holds back the events instead.
	enum class event_kind
	{
		key_down,
		key_up,
		button_down,
		button_up,
		wheel,
		text,
		other // motion, focus, and window events always reach the game
	};
	struct event_route
	{
		bool hide_from_game = false;
		bool mod_key_callback = false; // rom.inputs.on_key_pressed
	};
	event_route route_event(event_kind kind, bool overlay_open, bool imgui_wants_mouse, bool imgui_wants_keyboard, bool let_input_through);

	// ---- The state that the overlay uses. All calls are on the game's main thread. ----

	// Reads the preferences from this folder and makes the gui_toggle hotkey. Call before hotkey::init_hotkeys.
	// imgui_ini is the file for window places and sizes.
	void init(const std::filesystem::path& config_folder, const std::filesystem::path& imgui_ini);
	// False until init is called, for example when mods are off.
	bool ready();
	bool open_at_startup();
	bool onboarded();
	void set_onboarded();
	// "Let game input go through the GUI". Hell2Modding does not save it; Hell2Pomegranate does.
	bool let_input_through();
	void set_let_input_through(bool value);
	// Call once, after ImGui::CreateContext and before the first frame.
	void load_imgui_ini();
	// Call once in each frame. Saves window places and sizes when ImGui asks for it.
	void save_imgui_ini_if_needed();
	// The Windows virtual-key code of the toggle key (F10 by default). 0 while a new key is being chosen.
	uint8_t toggle_key();
	// Call once in each ImGui frame, after all windows. It replaces an empty or wrong key.
	void end_frame();
	// The contents of the "GUI" menu: the startup option and the key box.
	void draw_gui_menu();
	// The welcome window. Call only while the overlay is open and onboarded() is false.
	void draw_onboarding();
} // namespace h2gui
