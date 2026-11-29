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
#include <vector>
#include "imgui.h"
#include "backends/imgui_impl_metal.h"
#include "overlay.h"

namespace {
struct gui_callback {
	h2_gui_kind kind;
	std::string owner;
	std::function<void()> fn;
};
std::vector<gui_callback> g_callbacks;
std::atomic<bool> g_open{false}; // Hell2Modding default: is_open_at_startup = false (src/gui/gui.cpp:696)
bool g_want_mouse, g_want_keyboard;
bool g_ready;
double g_last_time;
long g_app_tick, g_last_build_tick = -100;
bool g_had_frames;
long g_frames_built;
} // namespace

std::recursive_mutex &h2_lua_mutex() {
	static std::recursive_mutex m;
	return m;
}

bool h2_gui_is_open() { return g_open; }
void h2_gui_toggle() {
	g_open = !g_open;
	logf_("overlay: %s", g_open ? "opened" : "closed");
}
bool h2_frames_active() { return g_ready && g_last_build_tick >= g_app_tick - 1; }
bool h2_want_capture_mouse() { return g_want_mouse; }
bool h2_want_capture_keyboard() { return g_want_keyboard; }

void h2_gui_add(h2_gui_kind kind, std::string owner, std::function<void()> fn) {
	std::lock_guard<std::recursive_mutex> lock(h2_lua_mutex());
	g_callbacks.push_back({kind, std::move(owner), std::move(fn)});
}

// Placeholder for lua_manager::process_file_watcher_queue (ReLoad hot reload). Runs every built frame.
static void process_file_watcher_queue() {}

static void register_demo_callbacks();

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
	register_demo_callbacks();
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
		// One submenu per mod, as in ReturnOfModdingBase lua_manager::draw_menu_bar_callbacks (lua_manager.cpp:473).
		std::vector<std::string> owners;
		for (auto &cb : g_callbacks)
			if (cb.kind == h2_gui_kind::menu_bar && std::find(owners.begin(), owners.end(), cb.owner) == owners.end())
				owners.push_back(cb.owner);
		for (auto &owner : owners) {
			if (ImGui::BeginMenu(owner.c_str())) {
				for (auto &cb : g_callbacks)
					if (cb.kind == h2_gui_kind::menu_bar && cb.owner == owner) cb.fn();
				ImGui::EndMenu();
			}
		}
		ImGui::EndMenu();
	}
	ImGui::EndMainMenuBar();
}

extern "C" void h2_overlay_build_frame(void) {
	std::lock_guard<std::recursive_mutex> lua_lock(h2_lua_mutex());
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
	process_file_watcher_queue();
	for (auto &cb : g_callbacks)
		if (cb.kind == h2_gui_kind::always) cb.fn();
	if (open) {
		draw_main_menu_bar();
		for (auto &cb : g_callbacks)
			if (cb.kind == h2_gui_kind::open_only) cb.fn();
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

// Stand-ins for what mods will register through rom.gui, one of each kind.
static void register_demo_callbacks() {
	h2_gui_add(h2_gui_kind::always, "h2macos-demo", [] {
		ImGuiViewport *vp = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(vp->Size.x - 10, vp->Size.y - 10), ImGuiCond_Always, ImVec2(1, 1));
		ImGui::SetNextWindowBgAlpha(0.35f);
		ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
		if (ImGui::Begin("h2macos always-draw", nullptr, f)) {
			ImGui::Text("h2macos always-draw: %.0f FPS, overlay %s", ImGui::GetIO().Framerate, h2_gui_is_open() ? "open" : "closed");
		}
		ImGui::End();
	});
	h2_gui_add(h2_gui_kind::menu_bar, "h2macos-demo", [] {
		static int clicks;
		if (ImGui::MenuItem("Click me")) clicks++;
		ImGui::Text("Clicked %d times", clicks);
	});
	h2_gui_add(h2_gui_kind::open_only, "h2macos-demo", [] {
		ImGui::SetNextWindowPos(ImVec2(40, 60), ImGuiCond_FirstUseEver);
		if (ImGui::Begin("h2macos")) {
			ImGui::Text("Built on the main thread, drawn on the render thread.");
			ImGui::Text("%.1f FPS", ImGui::GetIO().Framerate);
			static bool check = true;
			static int slider = 5;
			static char text[128] = "type here";
			ImGui::Checkbox("Checkbox", &check);
			ImGui::SliderInt("SliderInt", &slider, 0, 10);
			ImGui::InputText("InputText", text, sizeof text);
		}
		ImGui::End();
		ImGui::ShowDemoWindow();
	});
}
