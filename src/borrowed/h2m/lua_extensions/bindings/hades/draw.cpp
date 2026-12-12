// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/hades/draw.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Divergences are marked "Hell2Pomegranate:".
//
// Hell2Pomegranate: on Mac, DoDraw3D, DoDrawShadow3D and DoDraw3DThumbnail are inlined into sgg::RenderCommands::Run (only
// their function-local statics keep symbols), so upstream's three detours have no target, and
// GameAssetManager::GetTexture is inlined too. Ported: draw_set_mesh_visible (#21), and (#30) draw_set_visible (every
// mesh of the entry, through the same mesh_type toggle), draw_populate_entry_textures (through the inlined texture
// map) and draw_dump_pool_stats (safe reads). draw_swap_to_variant / draw_restore_stock need the DoDraw3D detour and
// stay "not yet supported" (data.cpp). The model-data layout below was checked against the Mac RenderCommands::Run
// (bucket walk at 0x100125c60, mesh loops at 0x1001263d8, 0x100127a2c, 0x100128b84): identical to Windows.
//
// Hell2Pomegranate: how a mesh is hidden (#103). Upstream sets mesh_type to 2, which DoDraw3D skips. On Mac that change made
// black blobs and pieces of the hidden mesh show on other models. ModelAnimation::PrepDraw and ComputeDrawBounds use only
// type-0 meshes, so a hidden main mesh left its model with no type-0 mesh and wrong draw bounds. So mesh_type does not
// change here. Frida probes on the three mesh checks of RenderCommands::Run skip a hidden mesh only when it is drawn (see
// install_mesh_probes). The probes go in at the first hide, so a game that never hides a mesh runs the code as it is.
#include "draw.hpp"

#include <hades2/pdb_symbol_map.hpp>
#include <hell2pomegranate/code_search.hpp>
#include <hooks/hooking.hpp>
#include <lua/lua_manager.hpp>
#include <atomic>
#include <map>
#include <memory/gm_address.hpp>
#include <mutex>
#include <shared_mutex>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include <mach/mach.h>
#include <mach/mach_vm.h>

extern "C"
{
#include "frida-gum.h"
}

namespace sgg
{
	// Hell2Pomegranate: from Hell2Modding hades_ida.hpp:105-108 (not borrowed whole).
	struct HashGuid
	{
		unsigned int mId;
	};
} // namespace sgg

namespace lua::hades::draw
{
	// ─── Game structs ─────────────────────────────────────────────────
	//
	// Only the fields we touch are named; unknown regions are
	// `char pad[]` so `sizeof` and offsetof match the engine's layout.
	// Access is always through safe_read_* helpers (see below) because
	// these pointers can be half-constructed during load and a wrong
	// guess here should log a fault, not crash.

	struct ModelDataNode;

	struct ModelDataHashTable
	{
		char pad_00[0x08];
		ModelDataNode** buckets; // +0x08
		uint64_t bucket_count;   // +0x10
	};
	static_assert(offsetof(ModelDataHashTable, buckets) == 0x08);
	static_assert(offsetof(ModelDataHashTable, bucket_count) == 0x10);

	struct GrannyMeshData
	{
		char pad_00[0x40];
		uint32_t texture_name_hash; // +0x40: feeds GetTexture
		uint32_t texture_handle;    // +0x44: resolved bindless handle
		uint32_t mesh_name_hash;    // +0x48: sgg::HashGuid of the mesh's name
		uint8_t mesh_type;          // +0x4C: 0 main, 1 outline, 2 shadow
		char pad_4D[3];
	};
	static_assert(offsetof(GrannyMeshData, texture_name_hash) == 0x40);
	static_assert(offsetof(GrannyMeshData, texture_handle) == 0x44);
	static_assert(offsetof(GrannyMeshData, mesh_name_hash) == 0x48);
	static_assert(offsetof(GrannyMeshData, mesh_type) == 0x4C);
	static_assert(sizeof(GrannyMeshData) == 0x50);

	struct ModelDataNode
	{
		uint32_t id;                       // +0x00: HashGuid.mId of the entry
		char pad_04[0x0C];
		GrannyMeshData* mesh_vec_begin;    // +0x10: eastl::vector<GrannyMeshData>::mpBegin
		GrannyMeshData* mesh_vec_end;      // +0x18: ::mpEnd
		char pad_20[0xA0];
		ModelDataNode* next;               // +0xC0: EASTL hashtable chain
	};
	static_assert(offsetof(ModelDataNode, id) == 0x00);
	static_assert(offsetof(ModelDataNode, mesh_vec_begin) == 0x10);
	static_assert(offsetof(ModelDataNode, mesh_vec_end) == 0x18);
	static_assert(offsetof(ModelDataNode, next) == 0xC0);

	// Mixing constants pulled from the game's integer-key hashtable
	// (multiply-xor-shift finalizer).  We have to match them exactly to
	// reproduce the same bucket index the game assigns to a given entry
	// hash: otherwise our bucket walk finds the wrong chain.
	constexpr uint32_t kEastlHashMix1 = 0x7feb352d;
	constexpr uint32_t kEastlHashMix2 = 0x846ca68b;

	// Sanity bounds: a live mModelData never exceeds these.
	constexpr uint64_t kMaxBucketCount  = 0x100000;
	constexpr int      kBucketWalkGuard = 32;
	constexpr size_t   kMaxMeshesPerEntry = 128;

	// Hell2Pomegranate: the values the probes put in the mesh_type register of a hidden mesh (#103). The main pass skips type 2
	// (0x100128b90 b.eq to the next mesh). The type-0 pass skips any value that is not 0. The shadow pass draws only type 2,
	// so 0xFF skips it.
	constexpr uint8_t kMeshTypeMainSkip   = 2;
	constexpr uint8_t kMeshTypeShadowSkip = 0xFF;

	// ─── SEH-protected pointer reads ──────────────────────────────────
	// The mModelData walk touches pointers that can be null or
	// half-initialized during load/unload.
	//
	// Hell2Pomegranate: no SEH; mach_vm_read_overwrite copies through the kernel and fails instead of faulting.

	static int safe_read(const void* addr, void* out_val, size_t size)
	{
		mach_vm_size_t read = 0;
		return mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)addr, size, (mach_vm_address_t)out_val, &read) == KERN_SUCCESS
		    && read == size;
	}

	static int safe_read_u64(const void* addr, uint64_t* out_val)
	{
		return safe_read(addr, out_val, sizeof(*out_val));
	}

	static int safe_read_u32(const void* addr, uint32_t* out_val)
	{
		return safe_read(addr, out_val, sizeof(*out_val));
	}

	static int safe_read_ptr(const void* addr, void** out_val)
	{
		return safe_read(addr, out_val, sizeof(*out_val));
	}

	// Hell2Pomegranate: Mac sgg::HashGuid::Lookup is `static HashGuid Lookup(const char*, size_t)`, with the result in w0;
	// upstream calls it as Lookup(&out, str, len), the MSVC hidden-return-pointer form (#4, mac-symbol-map.md §4).
	static sgg::HashGuid lookup_hash_guid(const std::string& str)
	{
		static auto Lookup = big::hades2_symbol_to_address["sgg::HashGuid::Lookup"].as_func<uint32_t(const char*, size_t)>();
		if (!Lookup)
		{
			return {};
		}
		return {Lookup(str.c_str(), str.size())};
	}

	// ─── Hashtable walker (shared between bindings) ───────────────────
	//
	// Returns the ModelDataNode for `entry_hash`, or nullptr if not
	// found / any read faults.  Every binding that reads per-mesh state
	// uses this: before extraction, each one inlined the same EASTL
	// mix + bucket walk.

	static ModelDataNode* find_model_data_node(uint32_t entry_hash)
	{
		auto mdata_addr = big::hades2_symbol_to_address["sgg::Granny3D::mModelData"];
		if (!mdata_addr) return nullptr;

		auto* table = mdata_addr.as<const ModelDataHashTable*>();

		ModelDataNode** buckets = nullptr;
		uint64_t bucket_count = 0;
		if (!safe_read_ptr(&table->buckets, (void**)&buckets)) return nullptr;
		if (!safe_read_u64(&table->bucket_count, &bucket_count)) return nullptr;
		if (!buckets || !bucket_count || bucket_count > kMaxBucketCount) return nullptr;

		uint32_t h = entry_hash;
		h = ((h >> 16) ^ h) * kEastlHashMix1;
		h = ((h >> 15) ^ h) * kEastlHashMix2;
		h = (h >> 16) ^ h;

		ModelDataNode* node = nullptr;
		if (!safe_read_ptr(&buckets[h % bucket_count], (void**)&node)) return nullptr;

		for (int guard = 0; node && guard < kBucketWalkGuard; ++guard)
		{
			uint32_t id = 0;
			if (!safe_read_u32(&node->id, &id)) return nullptr;
			if (id == entry_hash) return node;
			ModelDataNode* nxt = nullptr;
			if (!safe_read_ptr(&node->next, (void**)&nxt)) return nullptr;
			node = nxt;
		}
		return nullptr;
	}

	// Resolve the node's GrannyMeshData range.  Returns false on any
	// fault or if the range is empty / implausibly large.
	static bool get_entry_meshes(const ModelDataNode* node,
	                             GrannyMeshData** out_begin,
	                             size_t* out_count)
	{
		GrannyMeshData* vb = nullptr;
		GrannyMeshData* ve = nullptr;
		if (!safe_read_ptr(&node->mesh_vec_begin, (void**)&vb)) return false;
		if (!safe_read_ptr(&node->mesh_vec_end, (void**)&ve)) return false;
		if (!vb || !ve || ve < vb) return false;
		size_t count = (size_t)((uintptr_t)ve - (uintptr_t)vb) / sizeof(GrannyMeshData);
		if (count == 0 || count > kMaxMeshesPerEntry) return false;
		*out_begin = vb;
		*out_count = count;
		return true;
	}

	// ─── State ─────────────────────────────────────────────────────────

	static std::shared_mutex g_mutex;

	// Per-mesh hide set keyed by (entry_hash, mesh_hash).  Drives the
	// shadow-pass skip in hook_DoDrawShadow3D.
	struct MeshKey
	{
		uint32_t entry;
		uint32_t mesh;
		bool operator==(const MeshKey& o) const noexcept
		{ return entry == o.entry && mesh == o.mesh; }
	};
	struct MeshKeyHash
	{
		size_t operator()(const MeshKey& k) const noexcept
		{
			return (size_t)k.entry * 2654435761u ^ k.mesh;
		}
	};
	static std::unordered_set<MeshKey, MeshKeyHash> g_hidden_meshes;

	// Hell2Pomegranate: the draw-time skip (#103). Upstream detours DoDraw3D, DoDrawShadow3D and DoDraw3DThumbnail. On Mac they are
	// inlined into RenderCommands::Run, so a frida probe sits on each per-mesh check. Each check loads mesh_type (+0x4c) of
	// the GrannyMeshData at a register. The probe runs before the next instruction and, when that register holds a mesh
	// that draw_set_mesh_visible or draw_set_visible hid, changes the loaded value so the pass skips the mesh. Hidden
	// meshes are tracked by address (the GrannyMeshData vectors are filled once at load). Build 1.143476:
	//     0x1001263d8  ldrb w9, [x8, #0x4c];  cmp w9, #0x2;  b.ne   shadow pass: only type 2 draws
	//     0x100127a2c  ldrb w11, [x8, #0x4c]; cbnz w11              a pass that draws only type 0
	//     0x100128b84  ldrb w9, [x22, #0x4c]; cbz w9; cmp w9, #0x2  main pass: 0 draws, 1 outline, 2 skips
	// No branch in Run goes into the instructions after a probe site, so frida can patch them.
	static std::unordered_set<uintptr_t> g_hidden_mesh_ptrs;
	static std::atomic<bool> g_any_hidden_mesh{false};

	template<int mesh_reg, int type_reg, uint8_t skip_value>
	static void on_mesh_check(GumInvocationContext* ic, gpointer)
	{
		if (!g_any_hidden_mesh.load(std::memory_order_relaxed)) return;
		auto* cpu = (GumArm64CpuContext*)ic->cpu_context;
		std::shared_lock l(g_mutex);
		if (g_hidden_mesh_ptrs.count((uintptr_t)cpu->x[mesh_reg]))
		{
			cpu->x[type_reg] = skip_value;
		}
	}

	struct mesh_probe
	{
		const char* name;
		const h2_code_search::insn* sequence;
		size_t length;
		size_t site_index;
		GumInvocationListener* (*listener)();
	};

	template<int mesh_reg, int type_reg, uint8_t skip_value>
	static GumInvocationListener* make_listener()
	{
		static GumInvocationListener* listener = gum_make_probe_listener(on_mesh_check<mesh_reg, type_reg, skip_value>, nullptr, nullptr);
		return listener;
	}

	// Returns true when all three probes are in. If one sequence is not found exactly one time, no probe goes in, and
	// draw_set_mesh_visible reports that the hide is not available.
	static bool install_mesh_probes()
	{
		static std::mutex once_mutex;
		std::lock_guard once(once_mutex);
		static int state = 0; // 0 not tried, 1 in, -1 failed
		if (state != 0) return state == 1;
		state = -1;

		auto run = big::hades2_symbol_to_address["sgg::RenderCommands::Run"];
		if (!run)
		{
			LOG(ERROR) << "draw: sgg::RenderCommands::Run not found; meshes cannot be hidden";
			return false;
		}
		constexpr uint32_t kBranchCondMask = 0xff00001f; // b.cond, cbz, cbnz: keep the opcode and the register or condition
		// ldrb w9, [x8, #0x4c]; cmp w9, #0x2; b.ne
		static constexpr h2_code_search::insn kShadow[] = {{0x39413109}, {0x7100093f}, {0x54000001, kBranchCondMask}};
		// ldrb w11, [x8, #0x4c]; cbnz w11
		static constexpr h2_code_search::insn kType0[] = {{0x3941310b}, {0x3500000b, kBranchCondMask}};
		// ldrb w9, [x22, #0x4c]; cbz w9; cmp w9, #0x2
		static constexpr h2_code_search::insn kMain[] = {{0x394132c9}, {0x34000009, kBranchCondMask}, {0x7100093f}};
		const mesh_probe probes[] = {
		    {"shadow pass", kShadow, std::size(kShadow), 1, make_listener<8, 9, kMeshTypeShadowSkip>},
		    {"type-0 pass", kType0, std::size(kType0), 1, make_listener<8, 11, kMeshTypeMainSkip>},
		    {"main pass", kMain, std::size(kMain), 1, make_listener<22, 9, kMeshTypeMainSkip>},
		};
		// Search the function (0x6898 bytes in build 1.143476); the branch offsets can change in another build.
		const auto* code = run.as<const uint32_t*>();
		const uint32_t* sites[std::size(probes)] = {};
		for (size_t i = 0; i < std::size(probes); i++)
		{
			const auto found = h2_code_search::find_unique(code, 0x10000 / 4, probes[i].sequence, probes[i].length, probes[i].site_index);
			if (!found.site)
			{
				LOG(ERROR) << "draw: the " << probes[i].name << " mesh check is in RenderCommands::Run " << found.matches
				           << " times (expected 1); meshes cannot be hidden";
				return false;
			}
			sites[i] = found.site;
		}

		gum_init_embedded();
		GumInterceptor* interceptor = gum_interceptor_obtain();
		gum_interceptor_begin_transaction(interceptor);
		size_t attached = 0;
		for (; attached < std::size(probes); attached++)
		{
			const auto res = gum_interceptor_attach(interceptor, (gpointer)sites[attached], probes[attached].listener(), nullptr);
			if (res != GUM_ATTACH_OK)
			{
				LOG(ERROR) << "draw: could not attach the " << probes[attached].name << " probe (" << (int)res << ")";
				break;
			}
		}
		if (attached != std::size(probes))
		{
			// All or none: a mesh that is hidden in one pass and drawn in another looks wrong.
			for (size_t i = 0; i < attached; i++)
			{
				gum_interceptor_detach(interceptor, probes[i].listener());
			}
			gum_interceptor_end_transaction(interceptor);
			LOG(ERROR) << "draw: meshes cannot be hidden";
			return false;
		}
		gum_interceptor_end_transaction(interceptor);
		for (size_t i = 0; i < std::size(probes); i++)
		{
			LOG(INFO) << "draw: " << probes[i].name << " probe at " << (void*)sites[i];
		}
		state = 1;
		return true;
	}

	// Hell2Pomegranate: the hide that draw_set_mesh_visible does, shared with draw_set_visible (which hides a whole entry:
	// every mesh in it, in place of upstream's DoDraw3D detour). mesh_hash 0 means every mesh of the entry. The meshes keep
	// their mesh_type; the probes skip them (#103). Returns the number of meshes matched, -1 if the entry's meshes can't
	// be read, or -2 if the probes are not in.
	static int set_entry_meshes_visible(uint32_t entry_hash, uint32_t mesh_hash, bool visible)
	{
		ModelDataNode* node = find_model_data_node(entry_hash);
		if (!node)
		{
			return -1;
		}

		GrannyMeshData* meshes = nullptr;
		size_t mesh_count = 0;
		if (!get_entry_meshes(node, &meshes, &mesh_count)) return -1;

		if (!visible && !install_mesh_probes())
		{
			return -2;
		}

		int matched = 0;
		std::unique_lock l(g_mutex);
		if (mesh_hash)
		{
			if (visible)
				g_hidden_meshes.erase({entry_hash, mesh_hash});
			else
				g_hidden_meshes.insert({entry_hash, mesh_hash});
		}

		for (size_t i = 0; i < mesh_count; i++)
		{
			GrannyMeshData& gmd = meshes[i];
			uint32_t gmd_mesh_hash = 0;
			if (!safe_read_u32(&gmd.mesh_name_hash, &gmd_mesh_hash)) continue;
			if (mesh_hash && gmd_mesh_hash != mesh_hash) continue;

			if (visible)
				g_hidden_mesh_ptrs.erase((uintptr_t)&gmd);
			else
				g_hidden_mesh_ptrs.insert((uintptr_t)&gmd);
			matched++;
			// Don't break: toggle main+outline+shadow variants sharing
			// the same mesh-name hash together.
		}

		g_any_hidden_mesh = !g_hidden_mesh_ptrs.empty();
		return matched;
	}

	// Hell2Pomegranate: GameAssetManager::GetTexture is inlined on Mac. Its lookup (ModelAnimation::PrepDraw, 0x1000810b0) reads
	// the eastl::hash_map<HashGuid, TextureHandle> at sgg::AssetManager::INSTANCE + 0x280: buckets at +0x288, bucket
	// count at +0x290, nodes {u32 key, u32 handle, node* next}, the same hash mix as mModelData. On a miss the game
	// falls back to MISSING_TEXTURE_GUID and queues the texture; this only reports the miss.
	static bool lookup_texture_handle(uint32_t texture_hash, uint32_t* out_handle)
	{
		static auto instance_addr = big::hades2_symbol_to_address["sgg::AssetManager::INSTANCE"];
		if (!instance_addr) return false;
		uint8_t* manager = nullptr;
		if (!safe_read_ptr(instance_addr.as<void*>(), (void**)&manager) || !manager) return false;

		uint8_t** buckets = nullptr;
		uint64_t bucket_count = 0;
		if (!safe_read_ptr(manager + 0x288, (void**)&buckets)) return false;
		if (!safe_read_u64(manager + 0x290, &bucket_count)) return false;
		if (!buckets || !bucket_count || bucket_count > kMaxBucketCount) return false;

		uint32_t h = texture_hash;
		h = ((h >> 16) ^ h) * kEastlHashMix1;
		h = ((h >> 15) ^ h) * kEastlHashMix2;
		h = (h >> 16) ^ h;

		uint8_t* node = nullptr;
		if (!safe_read_ptr(&buckets[h % bucket_count], (void**)&node)) return false;
		for (int guard = 0; node && guard < kBucketWalkGuard; ++guard)
		{
			uint32_t key = 0;
			if (!safe_read_u32(node, &key)) return false;
			if (key == texture_hash)
			{
				return safe_read_u32(node + 4, out_handle);
			}
			if (!safe_read_ptr(node + 8, (void**)&node)) return false;
		}
		return false;
	}

	// ─── Registration ─────────────────────────────────────────────────

	void bind(sol::state_view& state, sol::table& lua_ext)
	{
		auto ns = lua_ext["data"].get_or_create<sol::table>();

		// Lua API: Function
		// Table: data
		// Name: draw_set_visible
		// Param: entry_name: string: Model entry name (e.g. "HecateBattle_Mesh").
		// Param: visible: boolean: true to show, false to hide.
		// Toggles visibility of a model entry.  Takes effect immediately.
		//
		// Hell2Pomegranate: hides every mesh of the entry (and its shadow) through the draw-time skip (#103); upstream skips the
		// entry's DoDraw3D / DoDrawShadow3D / DoDraw3DThumbnail calls, which are inlined on Mac.
		ns.set_function("draw_set_visible", [](const std::string& entry_name, bool visible) {
			sgg::HashGuid guid = lookup_hash_guid(entry_name);
			if (guid.mId == 0)
			{
				LOG(WARNING) << "draw_set_visible: '" << entry_name
				             << "': no HashGuid found (engine hash table not yet "
				                "populated, or entry name isn't registered); skipping";
				return;
			}
			const int matched = set_entry_meshes_visible(guid.mId, 0, visible);
			if (matched == -2)
			{
				LOG(WARNING) << "draw_set_visible: '" << entry_name << "': meshes cannot be hidden on this game build (see the log above)";
				return;
			}
			if (matched < 0)
			{
				LOG(WARNING) << "draw_set_visible: entry '" << entry_name << "' not in mModelData";
				return;
			}
			LOG(INFO) << "draw: " << entry_name << (visible ? " SHOW" : " HIDE") << " (hash=" << guid.mId << ", "
			          << matched << " meshes)";
		});

		// Lua API: Function
		// Table: data
		// Name: draw_dump_pool_stats
		// Returns: number: number of per-shader vertex buffers dumped.
		// Logs vertex-pool and index-pool capacity and cursor usage.
		// Diagnostic only: useful when tuning the pool size config
		// against a mod load-out.
		//
		// Hell2Pomegranate: every field is read with safe_read (the 72-byte ForgeGeometryBuffers stride is checked in
		// addStaticVertexBuffers, 0x1000cfb70; the Forge Buffer size word, see kForgeBufferSizeOffset).
		ns.set_function("draw_dump_pool_stats", []() -> int {
			constexpr size_t kCharacterVertexStride = 40;
			constexpr size_t kIndexByteStride       = 2;
			constexpr size_t kMaxGeoBuffersLogged   = 128;
			constexpr double kBytesPerMiB           = 1024.0 * 1024.0;

			auto draw_buf_vec = big::hades2_symbol_to_address["sgg::gStaticDrawBuffers"];
			auto idx_buf_ptr  = big::hades2_symbol_to_address["sgg::gStaticIndexBuffers"];
			auto idx_off_ptr  = big::hades2_symbol_to_address["sgg::gStaticIndexBufferOffset"];
			if (!draw_buf_vec || !idx_buf_ptr || !idx_off_ptr)
			{
				LOG(ERROR) << "draw_dump_pool_stats: symbols missing";
				return 0;
			}

			uint8_t* begin = nullptr;
			uint8_t* end   = nullptr;
			if (!safe_read_ptr(draw_buf_vec.as<uint8_t*>(), (void**)&begin) || !safe_read_ptr(draw_buf_vec.as<uint8_t*>() + 8, (void**)&end)
			    || !begin || end < begin)
			{
				LOG(ERROR) << "draw_dump_pool_stats: gStaticDrawBuffers unreadable";
				return 0;
			}
			constexpr size_t kGeoStride = 72; // sizeof(ForgeGeometryBuffers)
			// Hell2Pomegranate: the Forge Buffer's {mSize:32, mDescriptors:20, mMemoryUsage:3, mNodeIndex:4} word is at +0x30 in
			// the Metal build (addBuffer, 0x1002fb3cc-0x1002fb3fc); upstream (Windows) reads +0x38.
			constexpr size_t kForgeBufferSizeOffset = 0x30;
			const size_t count = (size_t)(end - begin) / kGeoStride;
			LOG(INFO) << "=== Static vertex pool stats (" << count << " geo buffers) ===";

			int logged = 0;
			for (size_t i = 0; i < count && i < kMaxGeoBuffersLogged; ++i)
			{
				uint8_t* geo     = begin + i * kGeoStride;
				uint8_t* buffer  = nullptr;
				uint32_t cursor  = 0;
				uint64_t size    = 0;
				if (!safe_read_ptr(geo + 0x20, (void**)&buffer) || !buffer) continue;
				if (!safe_read_u32(geo + 0x40, &cursor) || !safe_read_u64(buffer + kForgeBufferSizeOffset, &size)) continue;
				const uint32_t msize = (uint32_t)size; // low dword = bytes
				LOG(INFO) << "  geo[" << i << "]: capacity=" << msize / kBytesPerMiB << " MB  cursor=" << cursor << " verts (~"
				          << (uint64_t)cursor * kCharacterVertexStride / kBytesPerMiB << " MB @ " << kCharacterVertexStride << "B/vert)";
				logged++;
			}

			uint8_t* ibuf = nullptr;
			uint32_t ioff = 0;
			uint64_t isize = 0;
			if (safe_read_ptr(idx_buf_ptr.as<void*>(), (void**)&ibuf) && ibuf && safe_read_u32(idx_off_ptr.as<void*>(), &ioff)
			    && safe_read_u64(ibuf + kForgeBufferSizeOffset, &isize))
			{
				const uint32_t imsize = (uint32_t)isize;
				const uint64_t iused  = (uint64_t)ioff * kIndexByteStride;
				const double ipct     = imsize ? (100.0 * iused / imsize) : 0.0;
				LOG(INFO) << "  index buf: " << (iused / kBytesPerMiB) << " MB / " << (imsize / kBytesPerMiB) << " MB (" << ipct << "%)";
			}
			return logged;
		});

		// Lua API: Function
		// Table: data
		// Name: draw_populate_entry_textures
		// Param: entry_name: string
		// Returns: integer: number of textures populated.
		// Resolves the entry's mesh textures up-front.  Useful for
		// entries that aren't in the active scene (loaded-but-not-drawn
		// variants) so their first drawn frame doesn't render white.
		//
		// Hell2Pomegranate: through lookup_texture_handle (GetTexture is inlined); textures that aren't loaded yet are skipped and
		// logged instead of being queued.
		ns.set_function("draw_populate_entry_textures", [](const std::string& entry) -> int {
			sgg::HashGuid guid = lookup_hash_guid(entry);
			if (!guid.mId)
			{
				LOG(WARNING) << "draw_populate_entry_textures: hash=0 for '" << entry << "'";
				return 0;
			}

			ModelDataNode* node = find_model_data_node(guid.mId);
			if (!node)
			{
				LOG(WARNING) << "draw_populate_entry_textures: entry '" << entry << "' not found";
				return 0;
			}

			GrannyMeshData* meshes = nullptr;
			size_t mesh_count = 0;
			if (!get_entry_meshes(node, &meshes, &mesh_count)) return 0;

			int populated = 0;
			for (size_t i = 0; i < mesh_count; i++)
			{
				GrannyMeshData& gmd = meshes[i];

				// PrepDraw only fills the texture handle for main meshes;
				// outlines and shadows resolve through other paths.
				if (gmd.mesh_type != 0) continue;
				if (gmd.texture_name_hash == 0) continue;

				uint32_t old_handle = gmd.texture_handle;
				uint32_t new_handle = 0;
				if (!lookup_texture_handle(gmd.texture_name_hash, &new_handle))
				{
					LOG(INFO) << "draw_populate_entry_textures: '" << entry << "' mesh[" << i << "] texture "
					          << gmd.texture_name_hash << " isn't loaded yet; skipped";
					continue;
				}
				gmd.texture_handle = new_handle;

				LOG(INFO) << "draw_populate_entry_textures: '" << entry << "' mesh[" << i << "]"
				          << " name_hash=" << gmd.texture_name_hash
				          << " handle 0x" << std::hex << old_handle
				          << " -> 0x" << new_handle << std::dec;
				populated++;
			}
			LOG(INFO) << "draw_populate_entry_textures: '" << entry
			          << "' populated " << populated << " handle(s)";
			return populated;
		});

		// Lua API: Function
		// Table: data
		// Name: draw_set_mesh_visible
		// Param: entry_name: string: Model entry (e.g. "HecateHub_Mesh").
		// Param: mesh_name: string: Mesh name inside that entry (e.g. "TorusHubMesh").
		// Param: visible: boolean: true to show, false to hide.
		// Returns: boolean: true on success.
		// Finer-grained than draw_set_visible: toggles a single named
		// mesh inside an entry instead of the whole entry.
		ns.set_function("draw_set_mesh_visible", [](const std::string& entry,
		                                             const std::string& mesh_name,
		                                             bool visible) -> bool {
			// Hell2Pomegranate: Lookup through lookup_hash_guid (arm64 return convention).
			if (!big::hades2_symbol_to_address["sgg::HashGuid::Lookup"])
			{
				LOG(ERROR) << "draw_set_mesh_visible: Lookup missing";
				return false;
			}
			sgg::HashGuid entry_guid = lookup_hash_guid(entry);
			if (!entry_guid.mId)
			{
				LOG(WARNING) << "draw_set_mesh_visible: entry hash=0 for '" << entry << "'";
				return false;
			}
			sgg::HashGuid mesh_guid = lookup_hash_guid(mesh_name);
			if (!mesh_guid.mId)
			{
				LOG(WARNING) << "draw_set_mesh_visible: mesh hash=0 for '" << mesh_name << "'";
				return false;
			}

			const int matched = set_entry_meshes_visible(entry_guid.mId, mesh_guid.mId, visible);
			if (matched == -2)
			{
				LOG(WARNING) << "draw_set_mesh_visible: meshes cannot be hidden on this game build (see the log above)";
				return false;
			}
			if (matched < 0)
			{
				LOG(WARNING) << "draw_set_mesh_visible: entry '" << entry << "' not in mModelData";
				return false;
			}
			if (matched == 0)
			{
				LOG(WARNING) << "draw_set_mesh_visible: mesh '" << mesh_name
				             << "' not in entry '" << entry << "'";
				return false;
			}

			LOG(INFO) << "draw_set_mesh_visible: " << entry << "/" << mesh_name
			          << " -> " << (visible ? "show" : "hide")
			          << " (" << matched << " mesh" << (matched > 1 ? "es" : "") << ")";
			return true;
		});

		// Hell2Pomegranate: the probes that replace upstream's DoDraw3D / DoDrawShadow3D / DoDraw3DThumbnail detours go in at the
		// first hide (install_mesh_probes, #103).
	}
} // namespace lua::hades::draw
