// Hell2Pomegranate: borrowed from Hell2Modding src/hades2/bink_rendering/bink_rendering.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). See bink_rendering.hpp. Divergences are marked "Hell2Pomegranate:".
#include "hades2/bink_rendering.hpp"

#include "logger/logger.hpp"

#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

#include <atomic>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

extern "C"
{
#include "frida-gum.h"
}

using namespace h2_bink_rendering;

namespace
{
	using set_float_t  = void (*)(std::uint32_t guid, float x);
	using set_float2_t = void (*)(std::uint32_t guid, float x, float y);
	using set_float4_t = void (*)(std::uint32_t guid, float x, float y, float z, float w);

	set_float_t g_set_float;
	set_float2_t g_set_float2;
	set_float4_t g_set_float4;
	// The current effect is byte 0 of sgg::gDrawState.
	std::uint8_t* g_draw_state;
	const std::uint8_t* g_shader_effects;
	const char* const* g_string_buffer;
	// HashGuids that DoDraw makes the first time it runs, before any Bink case.
	const std::uint32_t* g_lerp_color_guid;
	const std::uint32_t* g_outline_threshold_guid;
	const std::uint32_t* g_step_size_guid;

	constexpr std::uint32_t k_no_guid = 0xffffffff;
	// The HashGuid of "OutlineBink", when DrawManager::Load asks for its slot.
	std::atomic<std::uint32_t> g_outline_bink_guid{k_no_guid};
	std::atomic<bool> g_probe_installed{false};

	bool effect_loaded(effect e)
	{
		const auto slot = static_cast<std::uint8_t>(e);
		return g_shader_effects[slot * k_effect_record_size + k_effect_record_slot] == slot;
	}

	effects_loaded loaded_effects()
	{
		return {effect_loaded(effect::multiply_and_lerp_yrb),
		        effect_loaded(effect::add_color_multiply_and_lerp_yrb),
		        g_outline_bink_guid.load(std::memory_order_relaxed) != k_no_guid && effect_loaded(effect::editor_outline)};
	}

	template<typename T>
	T read(std::uint64_t base, size_t offset)
	{
		T value;
		std::memcpy(&value, reinterpret_cast<const void*>(base + offset), sizeof value);
		return value;
	}

	// Upstream hook_bink_shader_dispatch (bink_rendering.cpp:66-91). Hell2Pomegranate: upstream changes the switch value
	// so that DoDraw goes to the flasher or outline case. The Mac flasher cases do not bind the movie planes, so this
	// probe stays in the Bink case. It changes the effect, and sets the values that the other case would set. The Bink
	// case then binds the planes to the new effect and draws. CmdRecord_CalculateCamera, which runs between, does not
	// change the effect or its values.
	void on_bink_case(GumInvocationContext* ic, gpointer)
	{
		auto* cpu            = reinterpret_cast<GumArm64CpuContext*>(ic->cpu_context);
		const auto drawable  = cpu->x[21];
		const auto has_movie = read<const void*>(drawable, k_drawable_movie) != nullptr;
		const auto draw = plan_bink_draw(read<std::uint8_t>(drawable, k_drawable_shader), has_movie, *g_draw_state,
		                                 loaded_effects());
		if (!draw.change)
		{
			return;
		}

		// SetResourceData* write to the values of the current effect, so set the effect first.
		*g_draw_state  = static_cast<std::uint8_t>(draw.use);
		const auto ext = cpu->x[20];
		if (draw.lerp_color)
		{
			const auto c = lerp_color(read<std::uint32_t>(ext, k_ext_flash_color));
			g_set_float4(*g_lerp_color_guid, c.r, c.g, c.b, c.a);
		}
		if (draw.outline)
		{
			// x25 is 0 only if the movie has no alpha plane and the default texture is missing. Then the mesh keeps
			// its texture, and the outline uses that.
			if (const auto alpha = cpu->x[25])
			{
				std::memcpy(reinterpret_cast<void*>(cpu->x[19] + k_mesh_texture), &alpha, sizeof alpha);
			}
			g_set_float(*g_outline_threshold_guid, read<float>(ext, k_ext_outline_threshold));
			g_set_float2(*g_step_size_guid, read<float>(ext, k_ext_step_size), read<float>(ext, k_ext_step_size + 4));
		}
	}

	// Hell2Pomegranate: DrawManager::Load gets the slot of each shader file from this function. "OutlineBink" goes into
	// the EditorOutline slot. The game function returns 0x28 (no slot) for a name it does not know, so this hook must be
	// installed before EffectNames is changed. The game returns the slot as a byte, extended to 32 bits.
	std::uint32_t hook_get_shader_effect_from_name(std::uint32_t name)
	{
		const auto known = g_outline_bink_guid.load(std::memory_order_relaxed);
		if (name == known)
		{
			return static_cast<std::uint32_t>(effect::editor_outline);
		}
		if (known == k_no_guid)
		{
			const char* buffer = *g_string_buffer;
			if (buffer && std::strcmp(buffer + name, k_outline_bink_name + k_effect_name_prefix) == 0)
			{
				g_outline_bink_guid.store(name, std::memory_order_relaxed);
				LOG(INFO) << "Bink rendering: OutlineBink.shader loads into the EditorOutline slot";
				return static_cast<std::uint32_t>(effect::editor_outline);
			}
		}
		return big::g_hooking->get_original<hook_get_shader_effect_from_name>()(name);
	}

	bool layout_is_expected()
	{
		for (const auto& expected : k_expected_instructions)
		{
			const auto address = big::hades2_symbol_to_address.find_mangled(expected.symbol);
			if (!address)
			{
				return false;
			}
			std::uint32_t instruction = 0;
			std::memcpy(&instruction, address.offset(static_cast<int32_t>(expected.offset)).as<void*>(), sizeof instruction);
			if (instruction != expected.instruction)
			{
				LOG(WARNING) << "Bink rendering: expected \"" << expected.text << "\" at " << expected.symbol << "+0x"
				             << std::hex << expected.offset << std::dec;
				return false;
			}
		}
		return true;
	}

	// Hell2Pomegranate: EffectNames is in __DATA_CONST, which is read-only after dyld starts the game.
	bool use_outline_bink_for_editor_outline(const char** names)
	{
		const char** entry = &names[static_cast<size_t>(effect::editor_outline)];
		if (std::strcmp(*entry, k_editor_outline_name) != 0)
		{
			LOG(WARNING) << "Bink rendering: EffectNames has \"" << *entry << "\" in the EditorOutline slot";
			return false;
		}
		const auto page_size = static_cast<std::uintptr_t>(getpagesize());
		auto* page           = reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(entry) & ~(page_size - 1));
		if (mprotect(page, page_size, PROT_READ | PROT_WRITE) != 0)
		{
			LOG(WARNING) << "Bink rendering: EffectNames cannot be changed";
			return false;
		}
		*entry = k_outline_bink_name;
		mprotect(page, page_size, PROT_READ);
		return true;
	}

	bool install_probe(void* site)
	{
		gum_init_embedded();
		GumInterceptor* interceptor              = gum_interceptor_obtain();
		static GumInvocationListener* listener = gum_make_probe_listener(on_bink_case, nullptr, nullptr);
		gum_interceptor_begin_transaction(interceptor);
		const auto result = gum_interceptor_attach(interceptor, site, listener, nullptr);
		gum_interceptor_end_transaction(interceptor);
		if (result != GUM_ATTACH_OK)
		{
			LOG(ERROR) << "Bink rendering: the DoDraw probe failed (" << static_cast<int>(result) << ")";
			return false;
		}
		return true;
	}
} // namespace

bool h2_bink_outlines_ready()
{
	return g_probe_installed.load(std::memory_order_relaxed) && loaded_effects().outline_bink;
}

// Upstream init_hooks (bink_rendering.cpp:106-150). Hell2Pomegranate: upstream also changes how addTexture maps the
// R8 alpha plane. That is not necessary here, because OutlineBink reads red.
void h2_init_bink_rendering()
{
	auto& map                    = big::hades2_symbol_to_address;
	const auto do_draw           = map.find_mangled(k_do_draw);
	const auto get_shader_effect = map.find_mangled("_ZN3sgg23getShaderEffectFromNameENS_8HashGuidE");
	const auto effect_names      = map.find_mangled("_ZN3sggL11EffectNamesE");
	const auto draw_state        = map.find_mangled("_ZN3sgg10gDrawStateE");
	const auto shader_effects    = map.find_mangled("_ZN3sgg14gShaderEffectsE");
	const auto string_buffer     = map.find_mangled("_ZN3sgg8HashGuid13gStringBufferE");
	const auto set_float  = map.find_mangled("_ZN3sgg13ForgeRenderer30CmdRecord_SetResourceDataFloatENS_8HashGuidEf");
	const auto set_float2 = map.find_mangled("_ZN3sgg13ForgeRenderer31CmdRecord_SetResourceDataFloat2ENS_8HashGuidEff");
	const auto set_float4 = map.find_mangled("_ZN3sgg13ForgeRenderer31CmdRecord_SetResourceDataFloat4ENS_8HashGuidEffff");
	const auto lerp_color_guid = map.find_mangled("_ZZN3sgg11DrawManager6DoDrawEPNS_10RenderMeshEjE13lerpColorGuid");
	const auto threshold_guid  = map.find_mangled("_ZZN3sgg11DrawManager6DoDrawEPNS_10RenderMeshEjE17uOutlineThreshold");
	const auto step_size_guid  = map.find_mangled("_ZZN3sgg11DrawManager6DoDrawEPNS_10RenderMeshEjE9uStepSize");

	if (!(do_draw && get_shader_effect && effect_names && draw_state && shader_effects && string_buffer && set_float
	      && set_float2 && set_float4 && lerp_color_guid && threshold_guid && step_size_guid))
	{
		LOG(WARNING) << "Bink rendering is off: a game symbol is missing";
		return;
	}
	if (!layout_is_expected())
	{
		LOG(WARNING) << "Bink rendering is off: the DoDraw code of the game is different";
		return;
	}

	g_set_float               = set_float.as_func<void(std::uint32_t, float)>();
	g_set_float2              = set_float2.as_func<void(std::uint32_t, float, float)>();
	g_set_float4              = set_float4.as_func<void(std::uint32_t, float, float, float, float)>();
	g_draw_state              = draw_state.as<std::uint8_t*>();
	g_shader_effects          = shader_effects.as<const std::uint8_t*>();
	g_string_buffer           = string_buffer.as<const char* const*>();
	g_lerp_color_guid         = lerp_color_guid.as<const std::uint32_t*>();
	g_outline_threshold_guid  = threshold_guid.as<const std::uint32_t*>();
	g_step_size_guid          = step_size_guid.as<const std::uint32_t*>();

	// Outlines: first the hook, then the name. If either fails, outlines on Bink animations stay off, and the sprite
	// outline hooks make no requests for them (h2_bink_outlines_ready).
	using helper = big::hooking::detour_hook_helper;
	helper::add_now<hook_get_shader_effect_from_name>("sgg::getShaderEffectFromName", get_shader_effect);
	if (!helper::original<hook_get_shader_effect_from_name>()
	    || !use_outline_bink_for_editor_outline(effect_names.as<const char**>()))
	{
		LOG(WARNING) << "Bink rendering: OutlineBink is not loaded, so Bink animations get no outlines";
	}

	if (install_probe(do_draw.offset(static_cast<int32_t>(k_probe_offset)).as<void*>()))
	{
		g_probe_installed.store(true, std::memory_order_relaxed);
		LOG(INFO) << "Bink rendering hooks installed";
	}
}
