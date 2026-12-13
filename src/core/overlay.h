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

// rom_glue.cpp: start the borrowed Lua layer (config, logger, Lua hooks). Called once from the dylib constructor.
void h2_rom_boot(void);
// Borrowed inputs.cpp (Hell2Pomegranate divergence): a key press the game will see, for rom.inputs.on_key_pressed.
void h2_inputs_key_down(int sdl_keycode, int sdl_mod);
// seams/hell2pomegranate/game_overrides.cpp: debug keys and V-Sync while the overlay is open (main thread).
// Called every built frame, before the ImGui frame.
void h2_game_overrides_frame(bool overlay_open);

#ifdef __cplusplus
}

#include <mutex>
struct ImDrawData;
struct ImGuiIO;

// ---- frame.mm (main thread) ----
// The Lua manager mutex (Hell2Modding lua_manager_extension::g_manager_mutex). The frame build holds it, so Lua
// ImGui callbacks run under it, as in Hell2Modding (src/gui/renderer.cpp:341-348). Defined in rom_glue.cpp.
std::recursive_mutex &h2_lua_mutex();
bool h2_gui_is_open();
void h2_gui_toggle();
// True while ImGui frames are being built (a save is loaded). Input is only fed to ImGui then.
bool h2_frames_active();
bool h2_want_capture_mouse();
bool h2_want_capture_keyboard();


// ---- rom_glue.cpp: the mods' ImGui callbacks (ReturnOfModdingBase lua_manager.cpp:473-562) ----
void h2_rom_process_file_watcher_queue(); // ReLoad hot reload; every built frame
void h2_rom_always_draw();                // rom.gui.add_always_draw_imgui; every built frame
void h2_rom_draw_menu_bar_callbacks();    // rom.gui.add_to_menu_bar; one submenu per mod, inside "Mods"
void h2_rom_draw_windows_menu();         // Hell2Modding's "Windows" menu (src/gui/gui.cpp:349-390)
void h2_rom_draw_config_menu();          // Hell2Modding's "Config" menu (src/gui/gui.cpp:292-295)
void h2_rom_draw_keybinds_menu();        // Hell2Modding's "Keybinds" menu (src/gui/gui.cpp:299-333)
void h2_rom_draw_debug_draw_menu();      // Hell2Modding's "Debug Draw" menu (src/gui/gui.cpp:380-437), extents only on Mac
void h2_rom_draw_dev_mode_menu();        // Hell2Pomegranate: the DEV MODE menu at the right end of the bar (#111); nothing draws when dev mode is off
void h2_rom_draw_independent_gui();       // rom.gui.add_imgui; only while the overlay is open

// ---- rom_glue.cpp: overlay preferences (gui_prefs.cpp; Hell2Modding src/gui/gui.cpp) ----
bool h2_gui_open_at_startup();  // "Open GUI at startup"; false if mods are off
bool h2_gui_onboarded();        // false until the user closes the welcome window; true if mods are off
int h2_gui_toggle_vk();         // Windows virtual-key code of the toggle key (F10 by default); 0 while it is changed
void h2_gui_draw_menu();        // contents of the "GUI" menu
void h2_gui_draw_onboarding();  // the welcome window; only while the overlay is open
void h2_gui_end_frame();        // once per frame, after all windows; also saves imgui.ini when needed
void h2_gui_load_imgui_ini();   // window places and sizes; once, after ImGui::CreateContext
bool h2_gui_let_input_through(); // "Let game input go through the GUI" (rom.inputs.let_game_input_go_through_gui_layer)
// kind is an h2gui::event_kind: 0 key down, 1 key up, 2 button down, 3 button up, 4 wheel, 5 text, 6 other.
void h2_gui_route_event(int kind, bool open, bool want_mouse, bool want_keyboard, bool *hide, bool *mod_callback);

// ---- input.mm (main thread) ----
void h2_input_feed(ImGuiIO &io, const void *sdl_event);

// ---- render.mm ----
void h2_render_install();                                // main thread, once
bool h2_render_display(float *w, float *h, float *scale); // drawable size in points + scale, once known
void *h2_render_device();                                 // id<MTLDevice>, bridged
void h2_render_submit(ImDrawData *draw_data, double time); // main thread, after ImGui::Render()
void h2_render_clear();                                   // main thread, when frames stop
#endif
