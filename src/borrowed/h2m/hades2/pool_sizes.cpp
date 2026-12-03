// Hell2Pomegranate: borrowed in part from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE), lines
// 3226-3316: the static vertex/index pool enlargement. Divergences are marked "Hell2Pomegranate:".
//
// Mods that add many character meshes blow through the default budgets, causing RequestBufferUpdate to fail on
// later-loaded meshes (weapons, enemies): they fall back to the placeholder "blank mesh" prop.
// Must run before ForgeRenderer init fires at game startup (DrawManager::Load). The config values are read here
// once; changing them requires a game restart.
//
// Hell2Pomegranate: on arm64 each pool size is one `movz wN, #imm16, lsl #16` instruction:
// - vertex pool, 64 MB: `mov w2, #0x4000000` in sgg::DrawManager::Load (+0x100c), the size it passes to
//   sgg::addStaticVertexBuffers for the 3D shader effect (upstream: in sgg::addShaderEffect);
// - index pool, 32 MB: `mov w8, #0x2000000` in sgg::addStaticVertexBuffers (+0x328).
// The immediate is rewritten after checking the whole instruction word.
#include <config/config.hpp>
#include <hades2/pdb_symbol_map.hpp>

extern "C"
{
#include "frida-gum.h"
}

namespace
{
	// movz (32-bit) with hw=1: 0x52a00000 | imm16 << 5 | Rd, value = imm16 << 16.
	uint32_t movz_lsl16(uint32_t value, uint32_t rd)
	{
		return 0x52a00000u | ((value >> 16) & 0xffffu) << 5 | rd;
	}

	bool patch_pool_size(const char* label, const char* function, uint32_t offset, uint32_t rd, uint32_t game_default_bytes, uint32_t target_bytes)
	{
		if (target_bytes == game_default_bytes)
		{
			LOG(INFO) << "Pool patch: [SKIP] " << label << " (matches game default)";
			return false;
		}
		if (target_bytes < game_default_bytes)
		{
			LOG(WARNING) << "Pool patch: [SKIP] " << label << " (configured " << (target_bytes >> 20) << " MB < game default "
			             << (game_default_bytes >> 20) << " MB: refusing to shrink)";
			return false;
		}
		if ((target_bytes & 0xffffu) || (target_bytes >> 16) > 0xffffu)
		{
			LOG(WARNING) << "Pool patch: [SKIP] " << label << " (" << target_bytes << " bytes doesn't fit one movz)";
			return false;
		}
		auto base = big::hades2_symbol_to_address[function];
		if (!base)
		{
			LOG(WARNING) << "Pool patch: [SKIP] " << label << " (" << function << " not found)";
			return false;
		}
		auto* site = base.as<uint32_t*>() + offset / 4;
		if (*site != movz_lsl16(game_default_bytes, rd))
		{
			LOG(WARNING) << "Pool patch: [SKIP] " << label << " (unexpected instruction, game updated?)";
			return false;
		}
		const uint32_t patched = movz_lsl16(target_bytes, rd);
		gum_init_embedded();
		if (!gum_memory_patch_code(site,
		                           4,
		                           [](gpointer mem, gpointer data)
		                           {
			                           *(uint32_t*)mem = *(const uint32_t*)data;
		                           },
		                           (gpointer)&patched))
		{
			LOG(WARNING) << "Pool patch: [SKIP] " << label << " (could not write the patch)";
			return false;
		}
		LOG(INFO) << "Pool patch: [OK  ] " << label << " " << (game_default_bytes >> 20) << " MB -> " << (target_bytes >> 20) << " MB";
		return true;
	}
} // namespace

void h2_patch_pool_sizes()
{
	static auto vertex_pool_mb = big::config::general->bind(
	    "Pool Sizes", "Static Vertex Pool (MB)", 128,
	    "Static vertex buffer pool allocated per shader effect.  Game "
	    "default is 64 MB.  Raise if mods adding many character mesh "
	    "entries cause weapons or enemies to render as the placeholder "
	    "'blank mesh' prop.  Lives in the DX12 upload heap (system RAM, "
	    "not VRAM).  Applied at DLL attach: restart to change.");

	static auto index_pool_mb = big::config::general->bind(
	    "Pool Sizes", "Static Index Pool (MB)", 64,
	    "Static index buffer pool allocated once globally.  Game default "
	    "is 32 MB.  Raise together with the vertex pool.");

	const uint32_t vertex_target = (uint32_t)vertex_pool_mb->get_value() << 20;
	const uint32_t index_target  = (uint32_t)index_pool_mb->get_value() << 20;

	patch_pool_size("Vertex Pool", "sgg::DrawManager::Load", 0x100c, 2, 0x04000000u, vertex_target);
	patch_pool_size("Index Pool", "sgg::addStaticVertexBuffers", 0x328, 8, 0x02000000u, index_target);
}
