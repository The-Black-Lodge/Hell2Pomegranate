// Hell2Pomegranate: a larger static vertex buffer for one shader effect, for the MelModelSwap known mod patch (#156).
// MelModelSwap 0.1.2 makes the 10 MB buffer of shader effect 34 into a 20 MB buffer with fixed addresses in the Windows
// game (GrowStaticVertexBuffer in granny_anim_swap.lua). These are the Mac equivalents. Only the size of a shader
// effect is different from Windows. Research: h2-workspace notes/hell2pomegranate/research/mel-model-swap.md.
#pragma once

#include <cstddef>
#include <cstdint>

namespace hell2pomegranate::model_swap
{
	// sgg::gShaderEffects: 40 entries of 0xc58 bytes (0xf28 on Windows). sgg::DrawManager::Load (0x1001eac64) finds an
	// entry with `umaddl x10, w0, #0xc58, gShaderEffects`, and keeps the result of sgg::addStaticVertexBuffers at +0x960.
	constexpr std::size_t kShaderEffectSize        = 0xc58;
	constexpr std::size_t kShaderEffectCount       = 40;
	constexpr std::size_t kGeometryBufferIndexOffset = 0x960;

	// sgg::gStaticDrawBuffers: an eastl::vector of sgg::ForgeGeometryBuffers (begin, end, capacity). An entry is 0x48
	// bytes. sgg::addStaticVertexBuffers puts the Buffer* at +0x20 and the size at +0x38.
	constexpr std::size_t kGeometryBuffersSize = 0x48;
	constexpr std::size_t kBufferOffset        = 0x20;
	constexpr std::size_t kBufferSizeOffset    = 0x38;

	// The BufferLoadDesc that sgg::addStaticVertexBuffers gives to addResource (0x1000cfbd0-0x1000cfc1c): 0x88 bytes,
	// ppBuffer at +0, the BufferDesc at +0x10. In the BufferDesc: the size at +0, 3 at +0xc, 4 at +0x10 and 0x200 at
	// +0x54. This is the same as on Windows.
	constexpr std::size_t kBufferLoadDescSize = 0x88;

	// The largest buffer that this makes. The game makes 64 MB for its largest effect.
	constexpr std::uint64_t kMaxBufferSize = 256ull << 20;

	// addResource(BufferLoadDesc*, SyncToken*).
	using add_resource_function = void (*)(void* desc, std::uint64_t* token);

	struct game
	{
		std::uint8_t* shader_effects;           // sgg::gShaderEffects
		std::uint8_t* const* draw_buffers;      // sgg::gStaticDrawBuffers: begin, end
		add_resource_function add_resource;
	};

	enum class result
	{
		grown,
		already_grown,     // the buffer has new_size: the mod file ran again
		bad_arguments,     // the effect is not 0 to 39, or the sizes are not old < new <= kMaxBufferSize
		no_game,           // a symbol of the game was not found
		no_buffer,         // the effect has no static vertex buffer
		unexpected_size,   // the buffer does not have old_size
		add_resource_failed,
	};

	// Makes a buffer of new_size for `effect` and puts it in place of the buffer of old_size. The old buffer stays
	// (MelModelSwap on Windows does the same). Writes nothing unless the result is `grown`.
	result grow_static_vertex_buffer(const game& game, std::int64_t effect, std::uint64_t new_size, std::uint64_t old_size);

	const char* describe(result result);

	// Registers the private functions "model_swap" (granny_animation_create_address, grow_static_vertex_buffer) with
	// mod_patches. Only in the game build (model_swap_lua.cpp).
	void register_private_functions();
} // namespace hell2pomegranate::model_swap
