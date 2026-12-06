// Hell2Pomegranate: word wrap for the text in mod windows.
//
// Hell2Modding does not wrap text in mod windows, so a long ImGui.Text line runs off the right edge of the window.
// Call wrap_mod_window_text() after a mod's ImGui.Begin or ImGui.BeginChild opens a window. Then ImGui.Text and the
// other text functions wrap at the right edge of the window.
//
// ImGui resets the wrap position each time a window begins, and it does not require a pop for this push
// (imgui.cpp, ErrorCheckEndWindowRecover: "NOT checking: DC.ItemWidth, DC.TextWrapPos").
#pragma once

#include <gui/imgui_include.hpp>

namespace h2gui
{
	// The wrap width for windows that set their width from their contents. The "Mod Info" menu uses the same width.
	inline constexpr float k_auto_width_wrap_em = 45.0f;

	inline void wrap_mod_window_text()
	{
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (window == nullptr || window->SkipItems)
		{
			return;
		}

		// The mod asked for a horizontal scroll bar, so it wants long lines.
		if (window->Flags & ImGuiWindowFlags_HorizontalScrollbar)
		{
			return;
		}

		// A window that sets its width from its contents cannot wrap at its own edge: the text would stay as narrow
		// as the window. Wrap at a fixed width instead.
		const bool auto_width = (window->Flags & ImGuiWindowFlags_AlwaysAutoResize) || window->AutoFitFramesX > 0
		                     || (window->ChildFlags & ImGuiChildFlags_AutoResizeX);
		if (auto_width)
		{
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * k_auto_width_wrap_em);
		}
		else
		{
			ImGui::PushTextWrapPos(0.0f); // the right edge of the window
		}
	}
} // namespace h2gui
