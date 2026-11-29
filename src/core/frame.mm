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
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <atomic>
#include <cxxabi.h>
#include "imgui.h"
#include "backends/imgui_impl_metal.h"
#include "overlay.h"

namespace {
std::atomic<bool> g_open{false}; // Hell2Modding default: is_open_at_startup = false (src/gui/gui.cpp:696)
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
	io.IniFilename = nullptr;
	io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NavEnableKeyboard;
	ImFontConfig cfg;
	cfg.SizePixels = 13.0f * scale;
	io.Fonts->AddFontDefault(&cfg);
	io.FontGlobalScale = 1.0f / scale;
	ImGui::StyleColorsDark();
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
		ImGui::TextUnformatted("Toggle: F10 or Insert");
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Mods")) {
		h2_rom_draw_menu_bar_callbacks(); // one submenu per mod (ReturnOfModdingBase lua_manager.cpp:473)
		ImGui::EndMenu();
	}
	ImGui::EndMainMenuBar();
}

extern "C" void h2_overlay_build_frame(void) {
	std::lock_guard<std::recursive_mutex> lua_lock(h2_lua_mutex());
	// Canary for #19: no C++ exception should still be registered as caught here, outside any handler. One would
	// be if Lua code longjmp'd out of a catch block.
	static bool warned_exception;
	if (!warned_exception && abi::__cxa_current_exception_type()) {
		warned_exception = true;
		logf_("warning: a C++ exception (%s) is still registered as caught on the main thread; something raised a Lua error inside a C++ catch handler (#19)",
			abi::__cxa_current_exception_type()->name());
	}
	if (!g_ready && !init_imgui()) return;

	float w, h, scale;
	h2_render_display(&w, &h, &scale);
	ImGuiIO &io = ImGui::GetIO();
	io.DisplaySize = ImVec2(w, h);
	io.DisplayFramebufferScale = ImVec2(scale, scale);
	double now = CACurrentMediaTime();
	io.DeltaTime = g_last_time > 0 && now > g_last_time ? (float)(now - g_last_time) : 1.0f / 60.0f;
	g_last_time = now;
	bool open = g_open;
	io.MouseDrawCursor = open; // the game hides the OS cursor and draws its own; Hell2Modding does the same when open

	ImGui::NewFrame();
	h2_rom_process_file_watcher_queue();
	h2_rom_always_draw();
	if (open) {
		draw_main_menu_bar();
		h2_rom_draw_independent_gui();
	}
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
