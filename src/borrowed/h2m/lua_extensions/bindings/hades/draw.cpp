// h2macos: borrowed from Hell2Modding src/lua_extensions/bindings/hades/draw.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Divergences are marked "h2macos:".
//
// h2macos: only draw_set_mesh_visible is ported (#21). On Mac, DoDraw3D, DoDrawShadow3D and DoDraw3DThumbnail are
// inlined into sgg::RenderCommands::Run (only their function-local statics keep symbols), so upstream's three detours
// have no target, and GameAssetManager::GetTexture is gone too. draw_set_visible, draw_swap_to_variant,
// draw_restore_stock (which need the DoDraw3D detour), draw_populate_entry_textures (GetTexture) and
// draw_dump_pool_stats (Forge buffer layouts unverified) stay "not yet supported" (data.cpp). The model-data layout
// below was checked against the Mac RenderCommands::Run (bucket walk at 0x100125c60, mesh loops at 0x1001263d8,
// 0x100127a2c, 0x100128b84): identical to Windows.
#include "draw.hpp"

#include <hades2/pdb_symbol_map.hpp>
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
	// h2macos: from Hell2Modding hades_ida.hpp:105-108 (not borrowed whole).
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

	// Body-pass hide: DoDraw3D's case-2 branch skips body render.
	// Shadow-pass hide: 0xFF is the shadow switch's default case.
	constexpr uint8_t kMeshTypeHidden     = 2;
	constexpr uint8_t kMeshTypeShadowSkip = 0xFF;
	static_assert(kMeshTypeHidden != kMeshTypeShadowSkip);

	// ─── SEH-protected pointer reads ──────────────────────────────────
	// The mModelData walk touches pointers that can be null or
	// half-initialized during load/unload.
	//
	// h2macos: no SEH; mach_vm_read_overwrite copies through the kernel and fails instead of faulting.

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

	// h2macos: Mac sgg::HashGuid::Lookup is `static HashGuid Lookup(const char*, size_t)`, with the result in w0;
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

	// h2macos: the shadow pass. Upstream detours DoDrawShadow3D and, for each hidden mesh of the entry being drawn,
	// sets mesh_type to kMeshTypeShadowSkip around the call. On Mac that function is inlined into
	// RenderCommands::Run, so a frida probe sits on its per-mesh check instead:
	//     ldrb w9, [x8, #0x4c]   ; mesh_type of the GrannyMeshData at x8
	//     cmp  w9, #0x2          ; <- probe here
	//     b.ne <next mesh>       ; the shadow pass draws only type-2 meshes
	// and, when x8 is a mesh draw_set_mesh_visible hid, makes w9 kMeshTypeShadowSkip so the mesh is skipped. Hidden
	// meshes are tracked by address (the GrannyMeshData vectors are filled once at load).
	static std::unordered_set<uintptr_t> g_hidden_mesh_ptrs;
	static std::atomic<bool> g_any_hidden_mesh{false};

	static void on_shadow_mesh_check(GumInvocationContext* ic, gpointer)
	{
		if (!g_any_hidden_mesh.load(std::memory_order_relaxed)) return;
		auto* cpu = (GumArm64CpuContext*)ic->cpu_context;
		std::shared_lock l(g_mutex);
		if (g_hidden_mesh_ptrs.count((uintptr_t)cpu->x[8]))
		{
			cpu->x[9] = kMeshTypeShadowSkip;
		}
	}

	static void install_shadow_mesh_probe()
	{
		static bool already_installed = false;
		if (already_installed) return;
		already_installed = true;

		auto run = big::hades2_symbol_to_address["sgg::RenderCommands::Run"];
		if (!run)
		{
			LOG(ERROR) << "draw: sgg::RenderCommands::Run not found; hidden meshes keep their shadows";
			return;
		}
		// Search the function (0x6898 bytes in build 1.143476) for the sequence above; the branch offset varies.
		constexpr uint32_t kLdrbW9X8MeshType = 0x39413109; // ldrb w9, [x8, #0x4c]
		constexpr uint32_t kCmpW9Two         = 0x7100093f; // cmp w9, #0x2
		constexpr uint32_t kBneMask = 0xff00001f, kBne = 0x54000001; // b.ne <imm19>
		const auto* code = run.as<const uint32_t*>();
		const uint32_t* site = nullptr;
		int matches = 0;
		for (size_t i = 0; i + 2 < 0x10000 / 4; i++)
		{
			if (code[i] == kLdrbW9X8MeshType && code[i + 1] == kCmpW9Two && (code[i + 2] & kBneMask) == kBne)
			{
				site = &code[i + 1];
				matches++;
			}
		}
		if (matches != 1)
		{
			LOG(ERROR) << "draw: shadow-pass mesh check found " << matches << " times in RenderCommands::Run (expected 1); hidden meshes keep their shadows";
			return;
		}

		gum_init_embedded();
		GumInterceptor* interceptor = gum_interceptor_obtain();
		static GumInvocationListener* listener = gum_make_probe_listener(on_shadow_mesh_check, nullptr, nullptr);
		gum_interceptor_begin_transaction(interceptor);
		const auto res = gum_interceptor_attach(interceptor, (gpointer)site, listener, nullptr);
		gum_interceptor_end_transaction(interceptor);
		if (res != GUM_ATTACH_OK)
		{
			LOG(ERROR) << "draw: could not attach the shadow-pass probe (" << (int)res << "); hidden meshes keep their shadows";
			return;
		}
		LOG(INFO) << "draw: shadow-pass probe at " << (void*)site;
	}

	// ─── Registration ─────────────────────────────────────────────────

	void bind(sol::state_view& state, sol::table& lua_ext)
	{
		auto ns = lua_ext["data"].get_or_create<sol::table>();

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
			// Saved original mesh_type, keyed by (entry_hash, mesh_hash,
			// idx).  The tuple key survives GMD vector reallocations:
			// unlikely in Hades II's static-load model, but free to guard.
			using SavedKey = std::tuple<uint32_t, uint32_t, size_t>;
			static std::map<SavedKey, uint8_t> g_saved_mesh_type;
			static std::mutex g_saved_mutex;

			// h2macos: Lookup through lookup_hash_guid (arm64 return convention).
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

			ModelDataNode* node = find_model_data_node(entry_guid.mId);
			if (!node)
			{
				LOG(WARNING) << "draw_set_mesh_visible: entry '" << entry << "' not in mModelData";
				return false;
			}

			GrannyMeshData* meshes = nullptr;
			size_t mesh_count = 0;
			if (!get_entry_meshes(node, &meshes, &mesh_count)) return false;

			int matched = 0;
			std::lock_guard lk(g_saved_mutex);
			{
				std::unique_lock l(g_mutex);
				if (visible)
					g_hidden_meshes.erase({entry_guid.mId, mesh_guid.mId});
				else
					g_hidden_meshes.insert({entry_guid.mId, mesh_guid.mId});
			}
			for (size_t i = 0; i < mesh_count; i++)
			{
				GrannyMeshData& gmd = meshes[i];
				uint32_t gmd_mesh_hash = 0;
				if (!safe_read_u32(&gmd.mesh_name_hash, &gmd_mesh_hash)) continue;
				if (gmd_mesh_hash != mesh_guid.mId) continue;

				uint8_t current_type = gmd.mesh_type;
				SavedKey key{entry_guid.mId, mesh_guid.mId, i};

				if (visible)
				{
					auto it = g_saved_mesh_type.find(key);
					if (it != g_saved_mesh_type.end())
					{
						gmd.mesh_type = it->second;
						g_saved_mesh_type.erase(it);
						// h2macos: shadow-pass probe bookkeeping (see on_shadow_mesh_check).
						std::unique_lock l(g_mutex);
						g_hidden_mesh_ptrs.erase((uintptr_t)&gmd);
					}
					// else: already visible: no-op
				}
				else
				{
					if (current_type != kMeshTypeHidden && !g_saved_mesh_type.count(key))
					{
						g_saved_mesh_type[key] = current_type;
						gmd.mesh_type = kMeshTypeHidden;
						// h2macos: shadow-pass probe bookkeeping (see on_shadow_mesh_check).
						std::unique_lock l(g_mutex);
						g_hidden_mesh_ptrs.insert((uintptr_t)&gmd);
					}
				}
				matched++;
				// Don't break: toggle main+outline+shadow variants sharing
				// the same mesh-name hash together.
			}
			{
				std::shared_lock l(g_mutex);
				g_any_hidden_mesh = !g_hidden_mesh_ptrs.empty();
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

		// h2macos: in place of upstream's DoDraw3D / DoDrawShadow3D / DoDraw3DThumbnail detours and the
		// DoDrawShadowCast3D code cave.
		install_shadow_mesh_probe();
	}

} // namespace lua::hades::draw
