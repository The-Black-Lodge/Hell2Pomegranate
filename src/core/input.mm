// Overlay prototype (ticket 11): SDL input into ImGui, on the main thread.
//
// Like Hell2Modding, ImGui sees input whether the overlay is open or closed (its wndproc always forwards to
// ImGui_ImplWin32_WndProcHandler, src/gui/renderer.cpp:285-300). Unlike Windows, we hide input from the game
// while the overlay is open and ImGui wants it.
#include "SDL_events.h"
#include "imgui.h"
#include "overlay.h"

static ImGuiKey map_key(SDL_Keycode k) {
	if (k >= SDLK_a && k <= SDLK_z) return (ImGuiKey)(ImGuiKey_A + (k - SDLK_a));
	if (k >= SDLK_0 && k <= SDLK_9) return (ImGuiKey)(ImGuiKey_0 + (k - SDLK_0));
	if (k >= SDLK_F1 && k <= SDLK_F12) return (ImGuiKey)(ImGuiKey_F1 + (k - SDLK_F1));
	switch (k) {
	case SDLK_TAB: return ImGuiKey_Tab; case SDLK_LEFT: return ImGuiKey_LeftArrow; case SDLK_RIGHT: return ImGuiKey_RightArrow;
	case SDLK_UP: return ImGuiKey_UpArrow; case SDLK_DOWN: return ImGuiKey_DownArrow; case SDLK_PAGEUP: return ImGuiKey_PageUp;
	case SDLK_PAGEDOWN: return ImGuiKey_PageDown; case SDLK_HOME: return ImGuiKey_Home; case SDLK_END: return ImGuiKey_End;
	case SDLK_INSERT: return ImGuiKey_Insert; case SDLK_DELETE: return ImGuiKey_Delete; case SDLK_BACKSPACE: return ImGuiKey_Backspace;
	case SDLK_SPACE: return ImGuiKey_Space; case SDLK_RETURN: return ImGuiKey_Enter; case SDLK_ESCAPE: return ImGuiKey_Escape;
	case SDLK_KP_ENTER: return ImGuiKey_KeypadEnter; case SDLK_LCTRL: return ImGuiKey_LeftCtrl; case SDLK_RCTRL: return ImGuiKey_RightCtrl;
	case SDLK_LSHIFT: return ImGuiKey_LeftShift; case SDLK_RSHIFT: return ImGuiKey_RightShift; case SDLK_LALT: return ImGuiKey_LeftAlt;
	case SDLK_RALT: return ImGuiKey_RightAlt; case SDLK_LGUI: return ImGuiKey_LeftSuper; case SDLK_RGUI: return ImGuiKey_RightSuper;
	case SDLK_MINUS: return ImGuiKey_Minus; case SDLK_EQUALS: return ImGuiKey_Equal; case SDLK_PERIOD: return ImGuiKey_Period;
	case SDLK_COMMA: return ImGuiKey_Comma; case SDLK_SLASH: return ImGuiKey_Slash; case SDLK_BACKQUOTE: return ImGuiKey_GraveAccent;
	default: return ImGuiKey_None;
	}
}

// Windows virtual-key code for an SDL key (winuser.h values). Key codes are VK codes on macOS too (ADR 0003): passed
// to ImGui as the native keycode, they make io.KeysDown[VK_*] (used by the borrowed ImGui.Hotkey widget) match Windows.
static int map_vk(SDL_Keycode k) {
	if (k >= SDLK_a && k <= SDLK_z) return 'A' + (k - SDLK_a);
	if (k >= SDLK_0 && k <= SDLK_9) return '0' + (k - SDLK_0);
	if (k >= SDLK_F1 && k <= SDLK_F12) return 0x70 + (k - SDLK_F1);
	if (k >= SDLK_F13 && k <= SDLK_F24) return 0x7C + (k - SDLK_F13);
	if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return 0x61 + (k - SDLK_KP_1);
	switch (k) {
	case SDLK_BACKSPACE: return 0x08; case SDLK_TAB: return 0x09; case SDLK_RETURN: return 0x0D; case SDLK_PAUSE: return 0x13;
	case SDLK_CAPSLOCK: return 0x14; case SDLK_ESCAPE: return 0x1B; case SDLK_SPACE: return 0x20; case SDLK_PAGEUP: return 0x21;
	case SDLK_PAGEDOWN: return 0x22; case SDLK_END: return 0x23; case SDLK_HOME: return 0x24; case SDLK_LEFT: return 0x25;
	case SDLK_UP: return 0x26; case SDLK_RIGHT: return 0x27; case SDLK_DOWN: return 0x28; case SDLK_PRINTSCREEN: return 0x2C;
	case SDLK_INSERT: return 0x2D; case SDLK_DELETE: return 0x2E; case SDLK_LGUI: return 0x5B; case SDLK_RGUI: return 0x5C;
	case SDLK_APPLICATION: return 0x5D; case SDLK_KP_0: return 0x60; case SDLK_KP_MULTIPLY: return 0x6A; case SDLK_KP_PLUS: return 0x6B;
	case SDLK_KP_MINUS: return 0x6D; case SDLK_KP_PERIOD: return 0x6E; case SDLK_KP_DIVIDE: return 0x6F; case SDLK_KP_ENTER: return 0x0D;
	case SDLK_NUMLOCKCLEAR: return 0x90; case SDLK_SCROLLLOCK: return 0x91; case SDLK_LSHIFT: return 0xA0; case SDLK_RSHIFT: return 0xA1;
	case SDLK_LCTRL: return 0xA2; case SDLK_RCTRL: return 0xA3; case SDLK_LALT: return 0xA4; case SDLK_RALT: return 0xA5;
	case SDLK_SEMICOLON: return 0xBA; case SDLK_EQUALS: return 0xBB; case SDLK_COMMA: return 0xBC; case SDLK_MINUS: return 0xBD;
	case SDLK_PERIOD: return 0xBE; case SDLK_SLASH: return 0xBF; case SDLK_BACKQUOTE: return 0xC0; case SDLK_LEFTBRACKET: return 0xDB;
	case SDLK_BACKSLASH: return 0xDC; case SDLK_RIGHTBRACKET: return 0xDD; case SDLK_QUOTE: return 0xDE;
	default: return -1;
	}
}

void h2_input_feed(ImGuiIO &io, const void *ev) {
	const SDL_Event &e = *(const SDL_Event *)ev;
	switch (e.type) {
	case SDL_MOUSEMOTION: io.AddMousePosEvent((float)e.motion.x, (float)e.motion.y); break;
	case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
		int b = e.button.button == SDL_BUTTON_LEFT ? 0 : e.button.button == SDL_BUTTON_RIGHT ? 1 : e.button.button == SDL_BUTTON_MIDDLE ? 2 : -1;
		if (b >= 0) io.AddMouseButtonEvent(b, e.type == SDL_MOUSEBUTTONDOWN);
		break;
	}
	case SDL_MOUSEWHEEL: io.AddMouseWheelEvent(e.wheel.preciseX, e.wheel.preciseY); break;
	case SDL_TEXTINPUT: io.AddInputCharactersUTF8(e.text.text); break;
	case SDL_KEYDOWN: case SDL_KEYUP: {
		Uint16 mod = e.key.keysym.mod;
		io.AddKeyEvent(ImGuiMod_Ctrl, (mod & KMOD_CTRL) != 0);
		io.AddKeyEvent(ImGuiMod_Shift, (mod & KMOD_SHIFT) != 0);
		io.AddKeyEvent(ImGuiMod_Alt, (mod & KMOD_ALT) != 0);
		io.AddKeyEvent(ImGuiMod_Super, (mod & KMOD_GUI) != 0);
		ImGuiKey k = map_key(e.key.keysym.sym);
		if (k != ImGuiKey_None) {
			io.AddKeyEvent(k, e.type == SDL_KEYDOWN);
			io.SetKeyEventNativeData(k, map_vk(e.key.keysym.sym), e.key.keysym.scancode);
		}
		break;
	}
	case SDL_WINDOWEVENT:
		if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) io.AddFocusEvent(false);
		else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) io.AddFocusEvent(true);
		break;
	}
}

static bool is_toggle_key(const SDL_Event &e) {
	// The "Open GUI key" (gui_prefs.cpp). F10 by default, because most Mac keyboards have no Insert key (Hell2Modding's
	// default). It is 0 while the user chooses a new key, so then no key toggles.
	int vk = h2_gui_toggle_vk();
	return vk != 0 && map_vk(e.key.keysym.sym) == vk;
}

extern "C" bool h2_overlay_filter_event(const void *ev) {
	const SDL_Event &e = *(const SDL_Event *)ev;
	if ((e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) && is_toggle_key(e)) {
		if (e.type == SDL_KEYDOWN && !e.key.repeat) h2_gui_toggle();
		// ImGui still gets the key. io.KeysDown[] changes only on key events, so a missed key-up would leave the key
		// down, and the key box would take it as the next key.
		if (h2_frames_active()) h2_input_feed(ImGui::GetIO(), ev);
		return true; // the toggle key never reaches the game
	}
	bool hide = false, mod_callback = e.type == SDL_KEYDOWN;
	// Feed ImGui only while frames are built; otherwise its input queue would grow with nothing draining it.
	if (h2_frames_active()) {
		h2_input_feed(ImGui::GetIO(), ev);
		// The order of gui_prefs.hpp h2gui::event_kind.
		int kind;
		switch (e.type) {
		case SDL_KEYDOWN: kind = 0; break;
		case SDL_KEYUP: kind = 1; break;
		case SDL_MOUSEBUTTONDOWN: kind = 2; break;
		case SDL_MOUSEBUTTONUP: kind = 3; break;
		case SDL_MOUSEWHEEL: kind = 4; break;
		case SDL_TEXTINPUT: case SDL_TEXTEDITING: kind = 5; break;
		default: kind = 6; break; // the game keeps tracking motion, focus and window events
		}
		h2_gui_route_event(kind, h2_gui_is_open(), h2_want_capture_mouse(), h2_want_capture_keyboard(), &hide, &mod_callback);
	}
	// rom.inputs.on_key_pressed: presses that no ImGui window uses (upstream fires them from the game's debug-key
	// handling, which still runs while the GUI is open).
	if (mod_callback && e.type == SDL_KEYDOWN && !e.key.repeat) h2_inputs_key_down(e.key.keysym.sym, e.key.keysym.mod);
	return hide;
}

// The game reads mouse buttons via SDL_GetMouseState; hide clicks while the open overlay owns the mouse, or while it is
// open and "Let game input go through the GUI" is off.
extern "C" bool h2_overlay_hide_mouse_buttons(void) {
	return h2_frames_active() && h2_gui_is_open() && (h2_want_capture_mouse() || !h2_gui_let_input_through());
}
