// Hell2Pomegranate: the overlay preferences and its welcome window. See gui_prefs.hpp for the Hell2Modding sources
// and the divergences.
#include "hell2pomegranate/gui_prefs.hpp"

#include "gui/widgets/imgui_hotkey.hpp"
#include "hell2pomegranate/saved_logs.hpp"
#include "input/hotkey.hpp"
#include "input/win32_keys.hpp"

#include <cerrno>
#include <fcntl.h>
#include <fstream>
#include <memory>
#include <sstream>
#include <unistd.h>

// clang-format off
#include <AsyncLogger/Logger.hpp>
using namespace al;
// clang-format on

namespace h2gui
{
	prefs_file read_prefs(const std::filesystem::path& path)
	{
		prefs_file result;
		std::error_code ec;
		const auto status = std::filesystem::symlink_status(path, ec);
		if (status.type() == std::filesystem::file_type::not_found)
		{
			return result;
		}
		if (ec || status.type() != std::filesystem::file_type::regular)
		{
			LOG(WARNING) << path.string() << " is not a regular file. The default GUI settings are used, and changes are not saved.";
			result.can_save = false;
			return result;
		}
		try
		{
			result.table = toml::parse_file(path.c_str());
		}
		catch (const std::exception& e)
		{
			LOG(WARNING) << "Cannot read " << path.string() << ". The default GUI settings are used, and changes are not saved: " << e.what();
			result.table.clear();
			result.can_save = false;
		}
		return result;
	}

	static bool replace_file_text(const std::filesystem::path& path, const std::string& text)
	{
		// Write a new file in the same folder, then rename it over the target.
		// An open reader keeps the previous file. A link is not replaced.
		if (path.empty() || !h2_can_replace_file(path))
		{
			return false;
		}
		const auto temp = path.string() + ".tmp." + std::to_string(getpid());
		const int fd = open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
		if (fd < 0)
		{
			return false;
		}
		const char *bytes = text.data();
		size_t left = text.size();
		bool ok = true;
		while (left > 0)
		{
			const ssize_t wrote = write(fd, bytes, left);
			if (wrote < 0)
			{
				if (errno == EINTR)
				{
					continue;
				}
				ok = false;
				break;
			}
			bytes += wrote;
			left -= static_cast<size_t>(wrote);
		}
		if (ok && fsync(fd) != 0)
		{
			ok = false;
		}
		if (close(fd) != 0)
		{
			ok = false;
		}
		if (!ok || rename(temp.c_str(), path.c_str()) != 0)
		{
			unlink(temp.c_str());
			return false;
		}
		return true;
	}

	bool write_prefs(const std::filesystem::path& path, const toml::table& table)
	{
		// An ofstream follows links, so refuse a path that is a link or not a regular file.
		if (!h2_can_replace_file(path))
		{
			LOG(WARNING) << "Hell2Pomegranate will not replace " << path.string() << " because it is a link or not a regular file.";
			return false;
		}
		std::ostringstream text;
		text << table;
		if (!text)
		{
			LOG(WARNING) << "Cannot save " << path.string();
			return false;
		}
		if (!replace_file_text(path, text.str()))
		{
			LOG(WARNING) << "Cannot save " << path.string();
			return false;
		}
		return true;
	}

	bool read_text_file(const std::filesystem::path& path, std::string& text)
	{
		std::error_code ec;
		if (std::filesystem::symlink_status(path, ec).type() != std::filesystem::file_type::regular || ec)
		{
			return false;
		}
		std::ifstream file(path, std::ios::in | std::ios::binary);
		if (!file.is_open())
		{
			return false;
		}
		text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		return !file.bad();
	}

	bool write_text_file(const std::filesystem::path& path, const std::string& text)
	{
		return replace_file_text(path, text);
	}

	bool get_bool(const toml::table& table, const char* name, bool default_value)
	{
		if (const auto value = table[name].value<bool>(); value && table[name].is_boolean())
		{
			return *value;
		}
		return default_value;
	}

	uint8_t checked_toggle_key(uint8_t new_key, uint8_t previous_key)
	{
		if (new_key == 0 || new_key == VK_ESCAPE)
		{
			return previous_key;
		}
		return new_key;
	}

	event_route route_event(event_kind kind, bool overlay_open, bool imgui_wants_mouse, bool imgui_wants_keyboard, bool let_input_through)
	{
		event_route route;
		route.mod_key_callback = kind == event_kind::key_down;
		// Releases always reach the game. If the game saw a key go down before the overlay opened, it must see it go up.
		if (!overlay_open || kind == event_kind::key_up || kind == event_kind::button_up || kind == event_kind::other)
		{
			return route;
		}
		const bool mouse = kind == event_kind::button_down || kind == event_kind::wheel;
		if (mouse ? imgui_wants_mouse : imgui_wants_keyboard)
		{
			// An ImGui window uses it: neither the game nor mod keybinds get it.
			route.hide_from_game   = true;
			route.mod_key_callback = false;
			return route;
		}
		route.hide_from_game = !let_input_through;
		return route;
	}

	namespace
	{
		bool g_ready;
		std::filesystem::path g_path;
		prefs_file g_file;
		bool g_open_at_startup;
		bool g_onboarded = true; // nothing to show until init reads the file
		bool g_let_input_through;
		std::filesystem::path g_imgui_ini;
		bool g_imgui_ini_can_save = true;
		// Hell2Modding gui.hpp:7 g_gui_toggle("gui_toggle", VK_INSERT). Made in init, so the tests can make their own.
		std::unique_ptr<big::hotkey> g_toggle;
		uint8_t g_last_good_key = VK_F10;
		bool g_key_box_active;

		void save()
		{
			if (!g_file.can_save)
			{
				return;
			}
			g_file.table.insert_or_assign(k_open_at_startup, g_open_at_startup);
			g_file.table.insert_or_assign(k_onboarded, g_onboarded);
			g_file.table.insert_or_assign(k_let_input_through, g_let_input_through);
			write_prefs(g_path, g_file.table);
		}

		// The key name without "VK_", for example "F10".
		const char* key_name(uint8_t key)
		{
			const char* name = ImGui::hotkey_detail::name_for_vk(key);
			return std::strncmp(name, "VK_", 3) == 0 ? name + 3 : name;
		}

		void key_box()
		{
			ImGui::Hotkey("Open GUI key", *g_toggle);
			if (ImGui::IsItemActive())
			{
				g_key_box_active = true;
			}
		}
	} // namespace

	void init(const std::filesystem::path& config_folder, const std::filesystem::path& imgui_ini)
	{
		g_path              = config_folder / k_file_name;
		g_imgui_ini         = imgui_ini;
		g_imgui_ini_can_save = true;
		g_file              = read_prefs(g_path);
		g_open_at_startup   = get_bool(g_file.table, k_open_at_startup, false);
		g_onboarded         = get_bool(g_file.table, k_onboarded, false);
		g_let_input_through = get_bool(g_file.table, k_let_input_through, false);
		if (!g_toggle)
		{
			g_toggle = std::make_unique<big::hotkey>("gui_toggle", VK_F10);
		}
		g_ready = true;
		// Like Hell2Modding init_pref, write the file with all its values. A file that could not be read is kept.
		save();
	}

	bool ready()
	{
		return g_ready;
	}

	bool open_at_startup()
	{
		return g_ready && g_open_at_startup;
	}

	bool onboarded()
	{
		return !g_ready || g_onboarded;
	}

	void set_onboarded()
	{
		g_onboarded = true;
		save();
	}

	bool let_input_through()
	{
		return g_let_input_through;
	}

	void set_let_input_through(bool value)
	{
		if (g_let_input_through != value)
		{
			g_let_input_through = value;
			save();
		}
	}

	void load_imgui_ini()
	{
		if (!g_ready || g_imgui_ini.empty())
		{
			return;
		}
		std::error_code ec;
		const auto type = std::filesystem::symlink_status(g_imgui_ini, ec).type();
		if (type == std::filesystem::file_type::not_found)
		{
			return;
		}
		std::string text;
		if (!read_text_file(g_imgui_ini, text))
		{
			// A link, a folder, or a file that cannot be read: keep it, and do not save over it.
			LOG(WARNING) << "Cannot read " << g_imgui_ini.string() << ". Window places are not saved.";
			g_imgui_ini_can_save = false;
			return;
		}
		ImGui::LoadIniSettingsFromMemory(text.data(), text.size());
	}

	void save_imgui_ini_if_needed()
	{
		ImGuiIO& io = ImGui::GetIO();
		if (!io.WantSaveIniSettings)
		{
			return;
		}
		io.WantSaveIniSettings = false;
		if (!g_ready || g_imgui_ini.empty() || !g_imgui_ini_can_save)
		{
			return;
		}
		size_t size      = 0;
		const char* data = ImGui::SaveIniSettingsToMemory(&size);
		if (!write_text_file(g_imgui_ini, std::string(data, size)))
		{
			LOG(WARNING) << "Cannot save " << g_imgui_ini.string() << ". Window places are not saved.";
			g_imgui_ini_can_save = false; // one warning, not one for each frame
		}
	}

	uint8_t toggle_key()
	{
		return g_toggle ? g_toggle->get_vk_value() : VK_F10;
	}

	void end_frame()
	{
		if (!g_toggle)
		{
			return;
		}
		// While the key box waits for a key, the key is 0. Check it only after the box is done.
		if (!g_key_box_active)
		{
			const uint8_t key   = g_toggle->get_vk_value();
			const uint8_t fixed = checked_toggle_key(key, g_last_good_key);
			if (fixed != key)
			{
				g_toggle->set_vk_value(fixed);
				big::hotkey::save_hotkeys_if_needed();
			}
			g_last_good_key = fixed;
		}
		g_key_box_active = false;
	}

	void draw_gui_menu()
	{
		if (!g_ready)
		{
			return;
		}
		if (ImGui::Checkbox("Open GUI at startup", &g_open_at_startup))
		{
			save();
		}
		key_box();
	}

	void draw_onboarding()
	{
		if (!g_ready || g_onboarded)
		{
			return;
		}
		constexpr const char* title = "Welcome to Hell2Pomegranate";
		if (!ImGui::IsPopupOpen(title))
		{
			ImGui::OpenPopup(title);
		}
		const ImGuiIO& io = ImGui::GetIO();
		ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(520.0f, 0.0f), ImGuiCond_Always);
		if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize))
		{
			const uint8_t key = toggle_key();
			if (key != 0)
			{
				ImGui::TextWrapped("Push %s to open or close the mod GUI.", key_name(key));
			}
			ImGui::TextWrapped("On some Mac keyboards, you must hold Fn when you push a function key, for example F10.");
			ImGui::Spacing();
			ImGui::TextWrapped("To use a different key, click the box and push the new key.");
			key_box();
			ImGui::Spacing();
			ImGui::TextWrapped("You can also change this key in the GUI menu.");
			ImGui::TextWrapped("Click Close to use the game again.");
			if (ImGui::Button("Close"))
			{
				set_onboarded();
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}
} // namespace h2gui
