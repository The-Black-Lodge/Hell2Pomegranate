// Overlay prototype (ticket 10), step 2: ImGui drawn over the game's Metal frame, input from SDL.
//
// Threads: the game's RenderThread presents frames, the main thread pumps SDL events.
// The render thread owns the ImGui context. The main thread only queues copied SDL events
// and reads atomic "want capture" flags to decide whether to hide events from the game.
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <atomic>
#include <mutex>
#include <vector>
#include "SDL_events.h"
#include "imgui.h"
#include "backends/imgui_impl_metal.h"

extern "C" void logf_(const char *fmt, ...);

static std::mutex g_event_mutex;
static std::vector<SDL_Event> g_events;
static std::atomic<bool> g_visible{true};
static std::atomic<bool> g_want_mouse{false}, g_want_keyboard{false};
static std::atomic<bool> g_installed{false};
static bool g_imgui_ready;
static double g_last_time;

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

static void feed_event(ImGuiIO &io, const SDL_Event &e) {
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
		bool down = e.type == SDL_KEYDOWN;
		Uint16 mod = e.key.keysym.mod;
		io.AddKeyEvent(ImGuiMod_Ctrl, (mod & KMOD_CTRL) != 0);
		io.AddKeyEvent(ImGuiMod_Shift, (mod & KMOD_SHIFT) != 0);
		io.AddKeyEvent(ImGuiMod_Alt, (mod & KMOD_ALT) != 0);
		io.AddKeyEvent(ImGuiMod_Super, (mod & KMOD_GUI) != 0);
		ImGuiKey k = map_key(e.key.keysym.sym);
		if (k != ImGuiKey_None) io.AddKeyEvent(k, down);
		break;
	}
	}
}

// Called on the main thread from the SDL_PollEvent hook. Returns true to hide the event from the game.
extern "C" bool h2_overlay_filter_event(const void *ev) {
	const SDL_Event &e = *(const SDL_Event *)ev;
	// Toggle with F10 or Insert (Mac keyboards often lack Insert). Hidden from the game.
	if (e.type == SDL_KEYDOWN && !e.key.repeat && (e.key.keysym.sym == SDLK_F10 || e.key.keysym.sym == SDLK_INSERT)) {
		g_visible = !g_visible;
		logf_("overlay: %s", g_visible ? "shown" : "hidden");
		return true;
	}
	if (e.type == SDL_KEYUP && (e.key.keysym.sym == SDLK_F10 || e.key.keysym.sym == SDLK_INSERT)) return true;
	if (!g_visible) return false;
	{
		std::lock_guard<std::mutex> lock(g_event_mutex);
		if (g_events.size() < 4096) g_events.push_back(e);
	}
	switch (e.type) {
	case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEWHEEL: return g_want_mouse;
	case SDL_KEYDOWN: case SDL_KEYUP: case SDL_TEXTINPUT: case SDL_TEXTEDITING: return g_want_keyboard;
	default: return false; // let the game keep tracking motion, focus and window events
	}
}

// The game reads mouse buttons via SDL_GetMouseState; hide clicks while ImGui owns the mouse.
extern "C" bool h2_overlay_hide_mouse_buttons(void) { return g_visible && g_want_mouse; }

static void draw_ui(void) {
	ImGui::SetNextWindowPos(ImVec2(40, 40), ImGuiCond_FirstUseEver);
	ImGui::Begin("h2macos");
	ImGui::Text("h2macos overlay prototype. F10 or Insert toggles.");
	ImGui::Text("%.1f FPS", ImGui::GetIO().Framerate);
	static bool check = true; static int slider = 5; static float color[3] = {0.8f, 0.3f, 0.2f};
	static char text[128] = "type here";
	ImGui::Checkbox("Checkbox", &check);
	ImGui::SliderInt("SliderInt", &slider, 0, 10);
	ImGui::InputText("InputText", text, sizeof text);
	ImGui::ColorEdit3("ColorEdit", color);
	ImGui::End();
	ImGui::ShowDemoWindow();
}

typedef void (*present_fn)(id, SEL, id);
static present_fn g_orig_present;

static void hook_presentDrawable(id cb, SEL sel, id drawable) {
	static std::atomic<long> calls{0};
	long n = ++calls;
	if (n == 1) logf_("overlay: presentDrawable: hooked call on %s (drawable %s)", class_getName(object_getClass(cb)), class_getName(object_getClass(drawable)));
	@autoreleasepool {
		id<CAMetalDrawable> d = (id<CAMetalDrawable>)drawable;
		if (g_visible && [d conformsToProtocol:@protocol(CAMetalDrawable)]) {
			id<MTLCommandBuffer> buf = (id<MTLCommandBuffer>)cb;
			id<MTLTexture> tex = d.texture;
			if (!g_imgui_ready) {
				IMGUI_CHECKVERSION();
				ImGui::CreateContext();
				ImGuiIO &io = ImGui::GetIO();
				io.IniFilename = nullptr;
				io.MouseDrawCursor = true; // the game hides the OS cursor and draws its own
				io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NavEnableKeyboard;
				float scale = d.layer ? (float)d.layer.contentsScale : 2.0f;
				ImFontConfig cfg; cfg.SizePixels = 13.0f * scale;
				io.Fonts->AddFontDefault(&cfg);
				io.FontGlobalScale = 1.0f / scale;
				ImGui::StyleColorsDark();
				ImGui_ImplMetal_Init(buf.device);
				g_imgui_ready = true;
				logf_("overlay: ImGui %s initialised, drawable %lux%lu, scale %.1f, format %lu", IMGUI_VERSION,
					(unsigned long)tex.width, (unsigned long)tex.height, scale, (unsigned long)tex.pixelFormat);
			}
			ImGuiIO &io = ImGui::GetIO();
			float scale = d.layer ? (float)d.layer.contentsScale : 2.0f;
			io.DisplaySize = ImVec2(tex.width / scale, tex.height / scale);
			io.DisplayFramebufferScale = ImVec2(scale, scale);
			double now = CACurrentMediaTime();
			io.DeltaTime = g_last_time > 0 ? (float)(now - g_last_time) : 1.0f / 60.0f;
			if (io.DeltaTime <= 0) io.DeltaTime = 1.0f / 60.0f;
			g_last_time = now;
			std::vector<SDL_Event> evs;
			{ std::lock_guard<std::mutex> lock(g_event_mutex); evs.swap(g_events); }
			for (auto &e : evs) feed_event(io, e);

			MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
			rpd.colorAttachments[0].texture = tex;
			rpd.colorAttachments[0].loadAction = MTLLoadActionLoad;
			rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
			ImGui_ImplMetal_NewFrame(rpd);
			ImGui::NewFrame();
			draw_ui();
			ImGui::Render();
			id<MTLRenderCommandEncoder> enc = [buf renderCommandEncoderWithDescriptor:rpd];
			ImGui_ImplMetal_RenderDrawData(ImGui::GetDrawData(), buf, enc);
			[enc endEncoding];
			g_want_mouse = io.WantCaptureMouse;
			g_want_keyboard = io.WantCaptureKeyboard;
		} else {
			g_want_mouse = false; g_want_keyboard = false;
		}
	}
	g_orig_present(cb, sel, drawable);
}

// Called once from the main thread (first sgg::App::Update), after the game has its Metal device.
extern "C" void h2_overlay_install(void) {
	if (g_installed.exchange(true)) return;
	@autoreleasepool {
		id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
		id<MTLCommandQueue> q = [dev newCommandQueue];
		id<MTLCommandBuffer> probe = [q commandBuffer];
		Class cls = object_getClass(probe);
		SEL sel = @selector(presentDrawable:);
		Method m = class_getInstanceMethod(cls, sel);
		if (!m) { logf_("overlay: %s has no presentDrawable:", class_getName(cls)); return; }
		IMP prev = class_replaceMethod(cls, sel, (IMP)hook_presentDrawable, method_getTypeEncoding(m));
		g_orig_present = (present_fn)(prev ? prev : method_getImplementation(m));
		logf_("overlay: swizzled -[%s presentDrawable:] (device %s)", class_getName(cls), dev.name.UTF8String);
	}
}
