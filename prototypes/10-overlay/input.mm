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
		if (k != ImGuiKey_None) io.AddKeyEvent(k, e.type == SDL_KEYDOWN);
		break;
	}
	case SDL_WINDOWEVENT:
		if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) io.AddFocusEvent(false);
		else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) io.AddFocusEvent(true);
		break;
	}
}

static bool is_toggle_key(const SDL_Event &e) {
	// F10 or Insert (Mac keyboards often lack Insert; Hell2Modding's default is Insert).
	return e.key.keysym.sym == SDLK_F10 || e.key.keysym.sym == SDLK_INSERT;
}

extern "C" bool h2_overlay_filter_event(const void *ev) {
	const SDL_Event &e = *(const SDL_Event *)ev;
	if ((e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) && is_toggle_key(e)) {
		if (e.type == SDL_KEYDOWN && !e.key.repeat) h2_gui_toggle();
		return true; // the toggle key never reaches the game
	}
	// Feed ImGui only while frames are built; otherwise its input queue would grow with nothing draining it.
	if (!h2_frames_active()) return false;
	h2_input_feed(ImGui::GetIO(), ev);
	if (!h2_gui_is_open()) return false;
	switch (e.type) {
	case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEWHEEL: return h2_want_capture_mouse();
	case SDL_KEYDOWN: case SDL_KEYUP: case SDL_TEXTINPUT: case SDL_TEXTEDITING: return h2_want_capture_keyboard();
	default: return false; // the game keeps tracking motion, focus and window events
	}
}

// The game reads mouse buttons via SDL_GetMouseState; hide clicks while the open overlay owns the mouse.
extern "C" bool h2_overlay_hide_mouse_buttons(void) {
	return h2_frames_active() && h2_gui_is_open() && h2_want_capture_mouse();
}
