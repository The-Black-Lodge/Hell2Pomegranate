// Hell2Pomegranate: no upstream counterpart. Windows always gives ImGui its input.
//
// The loader gives input to ImGui only while frames are built. If the player pushes a key and the frames stop (the game
// pauses in the background, or loads), ImGui does not get the release. It then keeps the key down. A held Enter, Tab or
// Escape key takes the focus from a text field immediately after each click, so the player cannot type.
#pragma once

#include "imgui.h"

namespace h2gui
{
	// Releases all keys and mouse buttons, and removes the events that wait. Keeps the mouse position, because ImGui gets a
	// new one only when the mouse moves. Call it before the first frame after a stop. Returns the number of held keys.
	inline int release_imgui_input(ImGuiIO& io)
	{
		int held = 0;
		for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; key++)
		{
			held += ImGui::IsKeyDown(static_cast<ImGuiKey>(key)) ? 1 : 0;
		}
		const ImVec2 mouse = io.MousePos;
		io.ClearEventsQueue();
		io.ClearInputKeys();
		io.MousePos = mouse;
		return held;
	}
} // namespace h2gui
