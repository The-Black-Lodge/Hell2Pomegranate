// Overlay prototype (ticket 11): draws the last finished ImGui frame over the game's Metal frame.
//
// The game's RenderThread calls presentDrawable: on the command buffer that holds the whole frame, after
// ending its encoders and before commit (research: imgui-metal-sdl.md). We swizzle that method on the
// concrete command-buffer class, encode one extra load/store pass onto the drawable, then call the original.
//
// The main thread hands over a draw-data snapshot (the main thread's draw lists are swapped out, not copied),
// as Hell2Modding does with ImDrawDataSnapshot (src/gui/renderer.cpp:835-930, 991-1044). Difference: we snap
// on the main thread right after ImGui::Render(), so the render thread only ever reads a finished snapshot.
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <atomic>
#include <mutex>
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_metal.h"
#include "overlay.h"

// ---- ImDrawDataSnapshot: from ocornut/imgui#1860 (MIT), as copied in Hell2Modding renderer.cpp:835-930 ----
namespace {
struct ImDrawDataSnapshotEntry {
	ImDrawList *SrcCopy = nullptr; // draw list owned by the main context
	ImDrawList *OurCopy = nullptr; // our copy
	double LastUsedTime = 0.0;
};

struct ImDrawDataSnapshot {
	ImDrawData DrawData;
	ImPool<ImDrawDataSnapshotEntry> Cache;
	float MemoryCompactTimer = 20.0f; // discard unused data after 20 seconds

	~ImDrawDataSnapshot() { Clear(); }
	ImGuiID GetDrawListID(ImDrawList *src_list) { return ImHashData(&src_list, sizeof(src_list)); }
	ImDrawDataSnapshotEntry *GetOrAddEntry(ImDrawList *src_list) { return Cache.GetOrAddByKey(GetDrawListID(src_list)); }

	void Clear() {
		for (int n = 0; n < Cache.GetMapSize(); n++)
			if (ImDrawDataSnapshotEntry *entry = Cache.TryGetMapData(n)) IM_DELETE(entry->OurCopy);
		Cache.Clear();
		DrawData.Clear();
	}

	// Swaps the source lists' buffers into ours, so src's lists are unusable afterwards (ImGui rebuilds them next frame).
	void SnapUsingSwap(ImDrawData *src, double current_time) {
		ImDrawData *dst = &DrawData;
		IM_ASSERT(src != dst && src->Valid);
		ImVector<ImDrawList *> backup_draw_list;
		backup_draw_list.swap(src->CmdLists);
		*dst = *src; // all fields except CmdLists[]
		backup_draw_list.swap(src->CmdLists);
		for (ImDrawList *src_list : src->CmdLists) {
			ImDrawDataSnapshotEntry *entry = GetOrAddEntry(src_list);
			if (entry->OurCopy == nullptr) {
				entry->SrcCopy = src_list;
				entry->OurCopy = IM_NEW(ImDrawList)(src_list->_Data);
			}
			IM_ASSERT(entry->SrcCopy == src_list);
			entry->SrcCopy->CmdBuffer.swap(entry->OurCopy->CmdBuffer);
			entry->SrcCopy->IdxBuffer.swap(entry->OurCopy->IdxBuffer);
			entry->SrcCopy->VtxBuffer.swap(entry->OurCopy->VtxBuffer);
			entry->SrcCopy->CmdBuffer.reserve(entry->OurCopy->CmdBuffer.Capacity);
			entry->SrcCopy->IdxBuffer.reserve(entry->OurCopy->IdxBuffer.Capacity);
			entry->SrcCopy->VtxBuffer.reserve(entry->OurCopy->VtxBuffer.Capacity);
			entry->LastUsedTime = current_time;
			dst->CmdLists.push_back(entry->OurCopy);
		}
		const double gc_threshold = current_time - MemoryCompactTimer;
		for (int n = 0; n < Cache.GetMapSize(); n++)
			if (ImDrawDataSnapshotEntry *entry = Cache.TryGetMapData(n)) {
				if (entry->LastUsedTime > gc_threshold) continue;
				IM_DELETE(entry->OurCopy);
				Cache.Remove(GetDrawListID(entry->SrcCopy), entry);
			}
	}
};

std::mutex g_draw_mutex; // guards g_snapshot
ImDrawDataSnapshot g_snapshot;
std::atomic<bool> g_has_snapshot{false};
std::atomic<float> g_disp_w{0}, g_disp_h{0}, g_disp_scale{0};
id<MTLDevice> g_device;
std::atomic<bool> g_installed{false};

typedef void (*present_fn)(id, SEL, id);
present_fn g_orig_present;
} // namespace

bool h2_render_display(float *w, float *h, float *scale) {
	*w = g_disp_w; *h = g_disp_h; *scale = g_disp_scale;
	return *w > 0 && *h > 0 && *scale > 0;
}

void *h2_render_device() { return (__bridge void *)g_device; }

void h2_render_submit(ImDrawData *draw_data, double time) {
	if (!draw_data || !draw_data->Valid) return;
	// The render thread holds this only while encoding. If it's busy, keep the previous snapshot (as Windows does).
	if (!g_draw_mutex.try_lock()) return;
	g_snapshot.SnapUsingSwap(draw_data, time);
	g_has_snapshot = true;
	g_draw_mutex.unlock();
}

void h2_render_clear() {
	std::lock_guard<std::mutex> lock(g_draw_mutex);
	g_has_snapshot = false;
	g_snapshot.DrawData.Clear(); // keep the cached lists; only stop drawing them
}

static void hook_presentDrawable(id cb, SEL sel, id drawable) {
	static std::atomic<long> calls{0};
	long n = ++calls;
	if (n == 1) logf_("overlay: presentDrawable: hooked call on %s (drawable %s, thread %p)", class_getName(object_getClass(cb)),
		class_getName(object_getClass(drawable)), (void *)pthread_self());
	@autoreleasepool {
		id<CAMetalDrawable> d = (id<CAMetalDrawable>)drawable;
		if ([d conformsToProtocol:@protocol(CAMetalDrawable)]) {
			id<MTLTexture> tex = d.texture;
			if (tex) {
			float scale = d.layer ? (float)d.layer.contentsScale : 2.0f;
			g_disp_scale = scale;
			g_disp_w = tex.width / scale;
			g_disp_h = tex.height / scale;
			if (g_has_snapshot) {
				std::lock_guard<std::mutex> lock(g_draw_mutex);
				if (g_has_snapshot && g_snapshot.DrawData.CmdListsCount > 0) {
					id<MTLCommandBuffer> buf = (id<MTLCommandBuffer>)cb;
					MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
					rpd.colorAttachments[0].texture = tex;
					rpd.colorAttachments[0].loadAction = MTLLoadActionLoad;
					rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
					ImGui_ImplMetal_NewFrame(rpd); // only records the framebuffer format; device objects already exist
					id<MTLRenderCommandEncoder> enc = [buf renderCommandEncoderWithDescriptor:rpd];
					ImGui_ImplMetal_RenderDrawData(&g_snapshot.DrawData, buf, enc);
					[enc endEncoding];
				}
			}
			}
		}
	}
	g_orig_present(cb, sel, drawable);
}

// Main thread, first sgg::App::Update, after the game has made its Metal device.
void h2_render_install() {
	if (g_installed.load()) return;
	@autoreleasepool {
		g_device = MTLCreateSystemDefaultDevice(); // the same device The Forge's GameController uses
		if (!g_device) { logf_("overlay: no Metal device"); return; }
		id<MTLCommandQueue> q = [g_device newCommandQueue];
		id<MTLCommandBuffer> probe = [q commandBuffer];
		Class cls = object_getClass(probe);
		SEL sel = @selector(presentDrawable:);
		Method m = class_getInstanceMethod(cls, sel);
		if (!m) { logf_("overlay: %s has no presentDrawable:", class_getName(cls)); return; }
		IMP prev = class_replaceMethod(cls, sel, (IMP)hook_presentDrawable, method_getTypeEncoding(m));
		g_orig_present = (present_fn)(prev ? prev : method_getImplementation(m));
		if (!g_orig_present) { logf_("overlay: presentDrawable: was not replaced"); return; }
		g_installed.store(true);
		logf_("overlay: swizzled -[%s presentDrawable:] (device %s)", class_getName(cls), g_device.name.UTF8String);
	}
}
