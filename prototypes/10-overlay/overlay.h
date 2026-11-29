// Overlay prototype (ticket 11): interfaces between the loader (C) and the ImGui overlay (ObjC++).
//
// Threads:
//   main thread   - sgg::App::Update (SDL_PollEvent, input) and sgg::World::Update (ImGui frame build, Lua).
//   RenderThread  - presentDrawable: on the frame's command buffer (draws the last finished snapshot).
#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void logf_(const char *fmt, ...);

// Main thread, start of every sgg::App::Update. The first call swizzles presentDrawable:.
void h2_overlay_app_tick(void);
// Main thread, on entry to sgg::World::Update when the inlined ScriptManager::Update will run
// (world active and Lua state present). Builds one ImGui frame.
void h2_overlay_build_frame(void);
// Main thread, from the SDL_PollEvent hook. Returns true to hide the event from the game.
bool h2_overlay_filter_event(const void *ev);
// Main thread, from the SDL_GetMouseState hook. True hides mouse buttons from the game.
bool h2_overlay_hide_mouse_buttons(void);

#ifdef __cplusplus
}

#include <functional>
#include <mutex>
#include <string>
struct ImDrawData;
struct ImGuiIO;

// ---- frame.mm (main thread) ----
// Stand-in for ReturnOfModdingBase's lua_manager_extension::g_manager_mutex. Held around the frame build,
// so Lua ImGui callbacks run under it, as in Hell2Modding (src/gui/renderer.cpp:341-348).
std::recursive_mutex &h2_lua_mutex();
bool h2_gui_is_open();
void h2_gui_toggle();
// True while ImGui frames are being built (a save is loaded). Input is only fed to ImGui then.
bool h2_frames_active();
bool h2_want_capture_mouse();
bool h2_want_capture_keyboard();

// The kinds of ImGui callback a mod can register (rom.gui), see ReturnOfModdingBase lua_manager.cpp:473-562.
enum class h2_gui_kind {
	always,    // gui.add_always_draw_imgui: every built frame, open or closed
	menu_bar,  // gui.add_to_menu_bar: inside the mod's submenu under "Mods"
	open_only, // gui.add_imgui: only while the overlay is open
};
void h2_gui_add(h2_gui_kind kind, std::string owner, std::function<void()> fn);

// ---- input.mm (main thread) ----
void h2_input_feed(ImGuiIO &io, const void *sdl_event);

// ---- render.mm ----
void h2_render_install();                                // main thread, once
bool h2_render_display(float *w, float *h, float *scale); // drawable size in points + scale, once known
void *h2_render_device();                                 // id<MTLDevice>, bridged
void h2_render_submit(ImDrawData *draw_data, double time); // main thread, after ImGui::Render()
void h2_render_clear();                                   // main thread, when frames stop
#endif
