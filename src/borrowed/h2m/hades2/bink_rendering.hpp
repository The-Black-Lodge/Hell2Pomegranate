// Hell2Pomegranate: borrowed from Hell2Modding src/hades2/bink_rendering/bink_rendering.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). DrawManager::DoDraw draws each drawable that has a Bink movie with the YUVA effect. It
// does not look at the shader that the drawable asks for. So Bink animations get no hit flashes and no outlines, and an
// outline request draws the animation a second time over itself. Upstream changes the shader switch of DoDraw on
// Windows. The Mac game has a different DoDraw, so this file does the same work in a different way:
// - Flashes: the Mac game has YRB versions of the two flasher effects. They use the same movie planes as YUVA, and
//   LerpColor. The Bink case of DoDraw uses the YRB effect and sets LerpColor, as the flasher cases do.
// - Outlines: upstream draws the outline effect with the alpha plane of the movie as the mesh texture. It also makes
//   the R8 alpha plane read red as alpha, because the outline shader reads alpha. The Mac game has OutlineBink.shader,
//   an outline shader that reads red. No effect slot loads it, so this file loads it into the EditorOutline slot. Only
//   the level editor uses that slot (DoDraw uses it only when ConfigOptions::EditingMode is set).
//
// This header has the parts that the tests can use without the game. The layout is from the Mac game (build 143476),
// read from its disassembly. styx (tuchandra/styx) found the same layout first.
#pragma once

#include <cstddef>
#include <cstdint>

namespace h2_bink_rendering
{
	// sgg::Drawable (upstream DrawableView, bink_rendering.cpp:16-25).
	inline constexpr size_t k_drawable_shader = 0x98;
	inline constexpr size_t k_drawable_movie  = 0x120;
	// sgg::RenderMesh::mTexturePtr (upstream RenderMeshView, bink_rendering.cpp:27-33).
	inline constexpr size_t k_mesh_texture = 0x30;
	// sgg::DrawableExt. The outline case of DoDraw reads the threshold and the step size, and the flasher cases read
	// the color.
	inline constexpr size_t k_ext_outline_threshold = 0x20;
	inline constexpr size_t k_ext_step_size         = 0x24;
	inline constexpr size_t k_ext_flash_color       = 0x2c;
	// sgg::gShaderEffects: one record for each effect. DrawManager::Load writes the effect number at +0x14 of the
	// record when it loads the shader.
	inline constexpr size_t k_effect_record_size = 0xc58;
	inline constexpr size_t k_effect_record_slot = 0x14;
	inline constexpr size_t k_effect_count       = 0x28;
	// DrawManager::Load reads the shader file name at this offset in each EffectNames string.
	inline constexpr size_t k_effect_name_prefix = 0x12;
	inline constexpr char k_editor_outline_name[] = "ShaderEffectType::EditorOutline";
	inline constexpr char k_outline_bink_name[]   = "ShaderEffectType::OutlineBink";
	static_assert(sizeof("ShaderEffectType::") - 1 == k_effect_name_prefix);

	// The mShader values of the switch in DoDraw (upstream bink_rendering.cpp:46-52).
	enum class shader : std::uint8_t
	{
		bink              = 1,
		outline           = 2,
		flasher           = 5,
		flasher_add_color = 6,
	};

	// The effect numbers (sgg::EShaderEffectType, the order of EffectNames).
	enum class effect : std::uint8_t
	{
		add_color_multiply_and_lerp_yrb = 0x02,
		editor_outline                  = 0x10,
		multiply_and_lerp_yrb           = 0x1b,
		yuva                            = 0x26,
	};

	// What the Bink case of DoDraw must do for one drawable.
	struct bink_draw
	{
		bool change = false;     // false: draw as the game does
		effect use{};            // the effect to use in place of YUVA
		bool lerp_color = false; // set LerpColor from the color of the DrawableExt
		bool outline    = false; // use the alpha plane as the mesh texture, and set the outline values
	};

	struct effects_loaded
	{
		bool multiply_and_lerp_yrb;
		bool add_color_multiply_and_lerp_yrb;
		bool outline_bink;
	};

	// Upstream hook_bink_shader_dispatch (bink_rendering.cpp:66-91). current_effect is the effect that the Bink case
	// set. It is not YUVA when the YUVA shader did not load, and then nothing changes.
	inline bink_draw plan_bink_draw(std::uint8_t drawable_shader, bool has_movie, std::uint8_t current_effect,
	                                const effects_loaded& loaded)
	{
		bink_draw draw;
		if (!has_movie || current_effect != static_cast<std::uint8_t>(effect::yuva))
		{
			return draw;
		}
		switch (static_cast<shader>(drawable_shader))
		{
		case shader::flasher:
			if (loaded.multiply_and_lerp_yrb)
			{
				draw = {true, effect::multiply_and_lerp_yrb, true, false};
			}
			break;
		case shader::flasher_add_color:
			if (loaded.add_color_multiply_and_lerp_yrb)
			{
				draw = {true, effect::add_color_multiply_and_lerp_yrb, true, false};
			}
			break;
		case shader::outline:
			if (loaded.outline_bink)
			{
				draw = {true, effect::editor_outline, false, true};
			}
			break;
		default: break;
		}
		return draw;
	}

	// The flasher cases of DoDraw: the color is R in the low byte, then G, B and A. Each part is divided by 255.
	struct rgba
	{
		float r, g, b, a;
	};

	inline rgba lerp_color(std::uint32_t color)
	{
		return {static_cast<float>(color & 0xff) / 255.0f,
		        static_cast<float>((color >> 8) & 0xff) / 255.0f,
		        static_cast<float>((color >> 16) & 0xff) / 255.0f,
		        static_cast<float>(color >> 24) / 255.0f};
	}

	// Hell2Pomegranate: instructions of the Mac game that these hooks depend on. If a game update changes one of them,
	// the hooks are not installed.
	struct expected_instruction
	{
		const char* symbol; // mangled, for find_mangled
		size_t offset;
		std::uint32_t instruction;
		const char* text;
	};

	inline constexpr char k_do_draw[]     = "_ZN3sgg11DrawManager6DoDrawEPNS_10RenderMeshEj";
	inline constexpr char k_load[]        = "_ZN3sgg11DrawManager4LoadEv";
	// The probe: the first instruction after the Bink case stores the YUVA effect. Only the Bink case runs it, and no
	// branch goes into the instructions that frida-gum moves.
	inline constexpr size_t k_probe_offset = 0x554;

	inline constexpr expected_instruction k_expected_instructions[] = {
	    // The registers at the probe: x21 the drawable, x20 the DrawableExt, x19 the RenderMesh, x25 the alpha plane.
	    {k_do_draw, 0x0c0, 0x394262ac, "ldrb w12, [x21, #0x98]"},
	    {k_do_draw, 0x0c8, 0xf94092ab, "ldr x11, [x21, #0x120]"},
	    // The Bink case: effect = YUVA (or 0 if the YUVA shader did not load), stored at gDrawState + 0.
	    {k_do_draw, 0x52c, 0x528004c9, "mov w9, #0x26"},
	    {k_do_draw, 0x548, 0xb00017ab, "adrp x11, gDrawState@PAGE"},
	    {k_do_draw, 0x54c, 0x912f016b, "add x11, x11, gDrawState@PAGEOFF"},
	    {k_do_draw, 0x550, 0x39000169, "strb w9, [x11]"},
	    // The probe site and the instructions that frida-gum moves.
	    {k_do_draw, 0x554, 0xad038560, "stp q0, q1, [x11, #0x70]"},
	    {k_do_draw, 0x558, 0xad048d62, "stp q2, q3, [x11, #0x90]"},
	    {k_do_draw, 0x55c, 0x3900917f, "strb wzr, [x11, #0x24]"},
	    {k_do_draw, 0x560, 0xf00212c9, "adrp x9, 0x10444c000"},
	    // After the probe, the Bink case calls CalculateCamera, binds the planes to the effect, and draws the mesh.
	    {k_do_draw, 0x988, 0x97fb8b46, "bl CmdRecord_CalculateCamera"},
	    {k_do_draw, 0x9d0, 0xf9001bf9, "str x25, [sp, #0x30]"},
	    {k_do_draw, 0xb04, 0xaa1303e0, "mov x0, x19"},
	    // The values that the flasher and outline cases read from the DrawableExt.
	    {k_do_draw, 0x860, 0xb9402e88, "ldr w8, [x20, #0x2c]"},
	    {k_do_draw, 0x9fc, 0xbd402280, "ldr s0, [x20, #0x20]"},
	    {k_do_draw, 0xa0c, 0x2d448680, "ldp s0, s1, [x20, #0x24]"},
	    // DrawManager::Load: the file name is EffectNames[i] + 0x12, and the slot is getShaderEffectFromName(name).
	    {k_load, 0x34c, 0x91004900, "add x0, x8, #0x12"},
	    {k_load, 0xf98, 0x97fb88f6, "bl getShaderEffectFromName"},
	};
} // namespace h2_bink_rendering
