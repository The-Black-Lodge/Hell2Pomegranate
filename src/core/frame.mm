// Overlay prototype (ticket 11), step 3: ImGui frames built on the game's main thread.
//
// Hell2Modding builds the frame in its sgg::ScriptManager::Update detour, under the Lua manager mutex,
// and only renders the result in Present (src/gui/renderer.cpp:314-348, 693-695). On Mac
// ScriptManager::Update is inlined into sgg::World::Update; the loader calls h2_overlay_build_frame()
// on entry to World::Update when that inlined block will run (see loader.c). So, like Windows, no ImGui
// appears until a save is loaded.
//
// The order inside a frame follows Hell2Modding gui::dx_on_tick (src/gui/gui.cpp:205-455): file-watcher
// queue, always-draw callbacks, then (only while open) the main menu bar and the open-only callbacks.
#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <atomic>
#include <cxxabi.h>
#include <string>
#include "imgui.h"
#include "backends/imgui_impl_metal.h"
#include "overlay.h"
#include "overlay_font.h"
#include "hell2pomegranate/imgui_input_reset.hpp"

// Hell2Modding src/gui/renderer.cpp:701-770 merges Chinese and Cyrillic glyphs.
// Arial Unicode is a regular file on macOS and holds both ranges.
static const char *k_overlay_font = "/System/Library/Fonts/Supplemental/Arial Unicode.ttf";

static const char *overlay_clipboard_get(void *) {
	@autoreleasepool {
		NSString *text = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
		static std::string copy;
		copy = text ? text.UTF8String : "";
		return copy.c_str();
	}
}

static void overlay_clipboard_set(void *, const char *text) {
	@autoreleasepool {
		NSPasteboard *board = [NSPasteboard generalPasteboard];
		[board clearContents];
		[board setString:[NSString stringWithUTF8String:text ? text : ""] forType:NSPasteboardTypeString];
	}
}

namespace {
std::atomic<bool> g_open{false}; // set on the first frame from "Open GUI at startup" (Hell2Modding gui.cpp:31)
bool g_first_frame_done;
bool g_want_mouse, g_want_keyboard;
bool g_ready;
double g_last_time;
long g_app_tick, g_last_build_tick = -100;
bool g_had_frames;
long g_frames_built;
} // namespace

bool h2_gui_is_open() { return g_open; }
void h2_gui_toggle() {
	g_open = !g_open;
	logf_("overlay: %s", g_open ? "opened" : "closed");
}
bool h2_frames_active() { return g_ready && g_last_build_tick >= g_app_tick - 1; }
bool h2_want_capture_mouse() { return g_want_mouse; }
bool h2_want_capture_keyboard() { return g_want_keyboard; }

static bool init_imgui() {
	float w, h, scale;
	if (!h2_render_display(&w, &h, &scale)) return false; // no frame presented yet
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO &io = ImGui::GetIO();
	io.IniFilename = nullptr; // ImGui's own file code follows links; gui_prefs.cpp reads and writes imgui.ini instead
	io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NavEnableKeyboard;
	io.GetClipboardTextFn = overlay_clipboard_get;
	io.SetClipboardTextFn = overlay_clipboard_set;
	ImFontConfig cfg;
	cfg.SizePixels = 13.0f * scale;
	io.Fonts->AddFontDefault(&cfg);
	if (h2_overlay_font_is_file(k_overlay_font)) {
		cfg.MergeMode = true;
		const float size = 13.0f * scale;
		ImFont *chinese = io.Fonts->AddFontFromFileTTF(k_overlay_font, size, &cfg, io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
		ImFont *cyrillic = io.Fonts->AddFontFromFileTTF(k_overlay_font, size, &cfg, io.Fonts->GetGlyphRangesCyrillic());
		logf_("overlay: system font for Chinese and Cyrillic: %s", (chinese && cyrillic) ? "added" : "not added");
	} else {
		logf_("overlay: system font for Chinese and Cyrillic was not found");
	}
	io.FontGlobalScale = 1.0f / scale;
	ImGui::StyleColorsDark();
	h2_gui_load_imgui_ini(); // Hell2Modding renderer.cpp:943 (imgui.ini in the Hell2Pomegranate folder)
	id<MTLDevice> dev = (__bridge id<MTLDevice>)h2_render_device();
	ImGui_ImplMetal_Init(dev);
	// Create the font texture and pipeline state here, so the render thread never touches io.Fonts.
	ImGui_ImplMetal_CreateDeviceObjects(dev);
	g_ready = true;
	logf_("overlay: ImGui %s initialised on main thread %p, display %.0fx%.0f pt, scale %.1f", IMGUI_VERSION,
		(void *)pthread_self(), w, h, scale);
	return true;
}

extern "C" void h2_overlay_app_tick(void) {
	if (++g_app_tick == 1) h2_render_install();
	bool active = h2_frames_active();
	if (g_had_frames && !active) {
		// World stopped updating (back at the main menu, or loading). Stop drawing the last frame.
		h2_render_clear();
		g_want_mouse = g_want_keyboard = false;
		g_had_frames = false;
		logf_("overlay: frames stopped at app tick %ld", g_app_tick);
	}
}

static void draw_main_menu_bar() {
	if (!ImGui::BeginMainMenuBar()) return;
	ImGui::SetNextWindowSize({400.0f, 0});
	if (ImGui::BeginMenu("GUI")) {
		h2_gui_draw_menu(); // Hell2Modding gui.cpp:264-279
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Mods")) {
		h2_rom_draw_menu_bar_callbacks(); // one submenu per mod (ReturnOfModdingBase lua_manager.cpp:473)
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Config")) {
		h2_rom_draw_config_menu(); // Hell2Modding gui.cpp:292-295
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Keybinds")) {
		h2_rom_draw_keybinds_menu(); // Hell2Modding gui.cpp:299-333
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Windows")) {
		h2_rom_draw_windows_menu(); // Hell2Modding gui.cpp:349-390
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Debug Draw")) {
		h2_rom_draw_debug_draw_menu(); // Hell2Modding gui.cpp:380-437
		ImGui::EndMenu();
	}
	h2_rom_draw_dev_mode_menu(); // Hell2Pomegranate: the DEV MODE menu at the right end of the bar (#111); nothing when dev mode is off
	ImGui::EndMainMenuBar();
}

extern "C" void h2_overlay_build_frame(void) {
	std::lock_guard<std::recursive_mutex> lua_lock(h2_lua_mutex());
	// Canary for #19: no C++ exception should still be registered as caught here, outside any handler. One would
	// be if Lua code longjmp'd out of a catch block.
	static bool warned_exception;
	if (!warned_exception && abi::__cxa_current_exception_type()) {
		warned_exception = true;
		logf_("warning: a C++ exception (%s) is still marked as caught on the main thread. A Lua error ran inside a C++ catch (#19)",
			abi::__cxa_current_exception_type()->name());
	}
	if (!g_ready && !init_imgui()) return;
	if (!g_first_frame_done) {
		g_first_frame_done = true;
		// Hell2Modding opens the GUI for its welcome window (gui.cpp:216-224) and at startup if the user asks (gui.cpp:31).
		if (h2_gui_open_at_startup() || !h2_gui_onboarded()) {
			g_open = true;
			logf_("overlay: opened on the first frame (%s)", h2_gui_onboarded() ? "open at startup" : "welcome window");
		}
	}

	float w, h, scale;
	h2_render_display(&w, &h, &scale);
	ImGuiIO &io = ImGui::GetIO();
	io.DisplaySize = ImVec2(w, h);
	io.DisplayFramebufferScale = ImVec2(scale, scale);
	double now = CACurrentMediaTime();
	io.DeltaTime = g_last_time > 0 && now > g_last_time ? (float)(now - g_last_time) : 1.0f / 60.0f;
	g_last_time = now;
	bool open = g_open;
	h2_game_overrides_frame(open);
	if (!g_had_frames) {
		const int held = h2gui::release_imgui_input(io);
		if (held) logf_("overlay: released %d key(s) that were down when the frames stopped", held);
	}
	io.MouseDrawCursor = open; // the game hides the OS cursor and draws its own; Hell2Modding does the same when open

	ImGui::NewFrame();
	h2_rom_process_file_watcher_queue();
	h2_rom_always_draw();
	if (open) {
		draw_main_menu_bar();
		h2_rom_draw_independent_gui();
		if (!h2_gui_onboarded()) h2_gui_draw_onboarding();
	}
	h2_gui_end_frame();
	ImGui::Render();
	h2_render_submit(ImGui::GetDrawData(), ImGui::GetTime());

	g_want_mouse = io.WantCaptureMouse;
	g_want_keyboard = io.WantCaptureKeyboard;
	g_last_build_tick = g_app_tick;
	long n = ++g_frames_built;
	if (!g_had_frames) {
		g_had_frames = true;
		logf_("overlay: frames started at app tick %ld (thread %p)", g_app_tick, (void *)pthread_self());
	}
	if (n == 1 || n == 600 || n % 36000 == 0) logf_("overlay: built %ld frames", n);
}
