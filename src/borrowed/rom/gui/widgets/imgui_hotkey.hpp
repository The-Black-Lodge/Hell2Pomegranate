// Hell2Pomegranate ImGui hotkey widgets. Lives under borrowed/rom so existing includes keep working.
#pragma once

#include <cmath>

#include "input/hotkey.hpp"
#include "input/win32_keys.hpp"

namespace ImGui
{
	// Display names for Windows virtual-key codes mods already store and show.
	inline const char* const key_names[] = {
	    "Unknown", "VK_LBUTTON", "VK_RBUTTON", "VK_CANCEL", "VK_MBUTTON", "VK_XBUTTON1", "VK_XBUTTON2", "Unknown", "VK_BACK",
	    "VK_TAB", "Unknown", "Unknown", "VK_CLEAR", "VK_RETURN", "Unknown", "Unknown", "VK_SHIFT", "VK_CONTROL", "VK_MENU",
	    "VK_PAUSE", "VK_CAPITAL", "VK_KANA", "Unknown", "VK_JUNJA", "VK_FINAL", "VK_KANJI", "Unknown", "VK_ESCAPE",
	    "VK_CONVERT", "VK_NONCONVERT", "VK_ACCEPT", "VK_MODECHANGE", "VK_SPACE", "VK_PRIOR", "VK_NEXT", "VK_END", "VK_HOME",
	    "VK_LEFT", "VK_UP", "VK_RIGHT", "VK_DOWN", "VK_SELECT", "VK_PRINT", "VK_EXECUTE", "VK_SNAPSHOT", "VK_INSERT",
	    "VK_DELETE", "VK_HELP", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "Unknown", "Unknown", "Unknown", "Unknown",
	    "Unknown", "Unknown", "Unknown", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q",
	    "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "VK_LWIN", "VK_RWIN", "VK_APPS", "Unknown", "VK_SLEEP", "VK_NUMPAD0",
	    "VK_NUMPAD1", "VK_NUMPAD2", "VK_NUMPAD3", "VK_NUMPAD4", "VK_NUMPAD5", "VK_NUMPAD6", "VK_NUMPAD7", "VK_NUMPAD8",
	    "VK_NUMPAD9", "VK_MULTIPLY", "VK_ADD", "VK_SEPARATOR", "VK_SUBTRACT", "VK_DECIMAL", "VK_DIVIDE", "VK_F1", "VK_F2",
	    "VK_F3", "VK_F4", "VK_F5", "VK_F6", "VK_F7", "VK_F8", "VK_F9", "VK_F10", "VK_F11", "VK_F12", "VK_F13", "VK_F14",
	    "VK_F15", "VK_F16", "VK_F17", "VK_F18", "VK_F19", "VK_F20", "VK_F21", "VK_F22", "VK_F23", "VK_F24", "Unknown",
	    "Unknown", "Unknown", "Unknown", "Unknown", "Unknown", "Unknown", "Unknown", "VK_NUMLOCK", "VK_SCROLL",
	    "VK_OEM_NEC_EQUAL", "VK_OEM_FJ_MASSHOU", "VK_OEM_FJ_TOUROKU", "VK_OEM_FJ_LOYA", "VK_OEM_FJ_ROYA", "Unknown",
	    "Unknown", "Unknown", "Unknown", "Unknown", "Unknown", "Unknown", "Unknown", "Unknown", "VK_LSHIFT", "VK_RSHIFT",
	    "VK_LCONTROL", "VK_RCONTROL", "VK_LMENU", "VK_RMENU"};

	namespace hotkey_detail
	{
		struct layout
		{
			ImGuiID id;
			ImVec2 label_size;
			ImVec2 size;
			ImRect frame_bb;
			ImRect total_bb;
		};

		inline const char* name_for_vk(uint8_t vk)
		{
			constexpr auto count = sizeof(key_names) / sizeof(key_names[0]);
			if (vk >= count)
			{
				return "Unknown";
			}
			return key_names[vk];
		}

		inline bool begin_item(const char* label, const ImVec2& size_arg, layout& out)
		{
			ImGuiWindow* window = ImGui::GetCurrentWindow();
			if (window->SkipItems)
			{
				return false;
			}

			ImGuiContext& g         = *GImGui;
			const ImGuiStyle& style = g.Style;
			out.id                  = window->GetID(label);
			out.label_size          = ImGui::CalcTextSize(label, NULL, true);
			out.size                = ImGui::CalcItemSize(size_arg, ImGui::CalcItemWidth(), out.label_size.y + style.FramePadding.y * 2.0f);
			out.frame_bb            = ImRect(window->DC.CursorPos + ImVec2(out.label_size.x + style.ItemInnerSpacing.x, 0.0f),
			                                 window->DC.CursorPos + out.size);
			out.total_bb            = ImRect(window->DC.CursorPos, out.frame_bb.Max);

			ImGui::ItemSize(out.total_bb, style.FramePadding.y);
			return ImGui::ItemAdd(out.total_bb, out.id, 0, ImGuiItemFlags_Inputable);
		}

		inline bool update_focus(const layout& item, bool& start_edit)
		{
			ImGuiContext& g    = *GImGui;
			ImGuiIO& io        = g.IO;
			ImGuiWindow* win   = ImGui::GetCurrentWindow();
			const bool hovered = ImGui::ItemHoverable(item.frame_bb, item.id, g.LastItemData.InFlags);
			start_edit         = false;

			if (hovered)
			{
				ImGui::SetHoveredID(item.id);
				g.MouseCursor = ImGuiMouseCursor_TextInput;
			}

			const bool focus_requested = g.ActiveId == item.id;
			const bool user_clicked    = hovered && io.MouseClicked[0];
			if (focus_requested || user_clicked)
			{
				if (g.ActiveId != item.id)
				{
					std::memset(io.KeysDown, 0, sizeof(io.KeysDown));
					start_edit = true;
				}
				ImGui::SetActiveID(item.id, win);
				ImGui::FocusWindow(win);
			}
			else if (io.MouseClicked[0] && g.ActiveId == item.id)
			{
				ImGui::ClearActiveID();
			}
			return g.ActiveId == item.id;
		}

		inline bool capture_key(uint8_t& key)
		{
			ImGuiIO& io  = GImGui->IO;
			bool changed = false;

			for (int vk = VK_BACK; vk <= VK_RMENU; ++vk)
			{
				if (io.KeysDown[vk])
				{
					key     = static_cast<uint8_t>(vk);
					changed = true;
					ImGui::ClearActiveID();
					break;
				}
			}

			if (IsKeyPressedMap(ImGuiKey_Escape))
			{
				key = 0;
				ImGui::ClearActiveID();
				return true;
			}
			return changed;
		}

		inline void draw(const char* label, const layout& item, uint8_t key, bool editing)
		{
			ImGuiContext& g         = *GImGui;
			const ImGuiStyle& style = g.Style;
			char text[64]           = "None";

			ImGui::RenderFrame(item.frame_bb.Min, item.frame_bb.Max, (ImColor)style.Colors[ImGuiCol_FrameBg], true, style.FrameRounding);
			if (key != 0 && !editing)
			{
				strcpy_s(text, name_for_vk(key));
			}
			else if (editing)
			{
				strcpy_s(text, "<Press a key>");
			}

			const ImRect clip(item.frame_bb.Min.x, item.frame_bb.Min.y, item.frame_bb.Min.x + item.size.x, item.frame_bb.Min.y + item.size.y);
			ImGui::RenderTextClipped(item.frame_bb.Min + style.FramePadding,
			                         item.frame_bb.Max - style.FramePadding,
			                         text,
			                         NULL,
			                         NULL,
			                         style.ButtonTextAlign,
			                         &clip);
			if (item.label_size.x > 0)
			{
				ImGui::RenderText(ImVec2(item.total_bb.Min.x, item.frame_bb.Min.y + style.FramePadding.y), label);
			}
		}
	} // namespace hotkey_detail

	// The key argument of the ImGui.Hotkey Lua binding. Hell2Modding builds sol2 without argument checks, so there any
	// value is read as llround(lua_tonumber(value)): nil, tables, and text that is not a number become 0 (no key).
	// Hell2Pomegranate keeps the checks on, so this does the same conversion. Some mods pass nil every frame
	// (Jowday-DamageMeter looks up a name in a number-to-name table).
	inline uint8_t hotkey_key_from_lua(const sol::object& key)
	{
		lua_State* L = key.lua_state();
		if (L == nullptr)
		{
			return 0;
		}
		key.push(L);
		const lua_Number number = lua_tonumber(L, -1);
		lua_pop(L, 1);
		return static_cast<uint8_t>(std::llround(number));
	}

	inline std::pair<bool, uint8_t> Hotkey_simple(const char* label, uint8_t current_hotkey, std::optional<ImVec2> size_arg)
	{
		hotkey_detail::layout item{};
		if (!size_arg.has_value())
		{
			size_arg = ImVec2();
		}
		if (!hotkey_detail::begin_item(label, *size_arg, item))
		{
			return {false, current_hotkey};
		}

		bool start_edit    = false;
		const bool editing = hotkey_detail::update_focus(item, start_edit);
		if (start_edit)
		{
			current_hotkey = 0;
		}

		bool value_changed = false;
		if (editing)
		{
			uint8_t key    = current_hotkey;
			value_changed  = hotkey_detail::capture_key(key);
			current_hotkey = key;
		}

		hotkey_detail::draw(label, item, current_hotkey, editing);
		return {value_changed, current_hotkey};
	}

	inline bool Hotkey(const char* label, big::hotkey& hotkey_data, const ImVec2& size_arg = {})
	{
		hotkey_detail::layout item{};
		if (!hotkey_detail::begin_item(label, size_arg, item))
		{
			return false;
		}

		bool start_edit    = false;
		const bool editing = hotkey_detail::update_focus(item, start_edit);
		if (start_edit)
		{
			hotkey_data.set_vk_value(0);
		}

		bool value_changed = false;
		if (editing)
		{
			uint8_t key   = hotkey_data.get_vk_value();
			value_changed = hotkey_detail::capture_key(key);
			hotkey_data.set_vk_value(key);
		}

		hotkey_detail::draw(label, item, hotkey_data.get_vk_value(), editing);
		if (value_changed)
		{
			big::hotkey::save_hotkeys_if_needed();
		}
		return value_changed;
	}
} // namespace ImGui
