// The choices that the Bink rendering probe makes in the Bink case of DrawManager::DoDraw.
#include "test.hpp"

#include "hades2/bink_rendering.hpp"

#include <cstdint>
#include <cstring>

using namespace h2test;
using namespace h2_bink_rendering;

namespace
{
	constexpr effects_loaded k_all_loaded{true, true, true};
	constexpr auto k_yuva = static_cast<std::uint8_t>(effect::yuva);

	std::uint8_t value(shader s)
	{
		return static_cast<std::uint8_t>(s);
	}
} // namespace

TEST("a Bink flash uses the YRB flasher effect and sets LerpColor")
{
	auto draw = plan_bink_draw(value(shader::flasher), true, k_yuva, k_all_loaded);
	CHECK(draw.change && draw.use == effect::multiply_and_lerp_yrb && draw.lerp_color && !draw.outline);

	draw = plan_bink_draw(value(shader::flasher_add_color), true, k_yuva, k_all_loaded);
	CHECK(draw.change && draw.use == effect::add_color_multiply_and_lerp_yrb && draw.lerp_color && !draw.outline);
}

TEST("a Bink outline uses OutlineBink in the EditorOutline slot and the alpha plane")
{
	const auto draw = plan_bink_draw(value(shader::outline), true, k_yuva, k_all_loaded);
	CHECK(draw.change && draw.use == effect::editor_outline && draw.outline && !draw.lerp_color);
}

TEST("the Bink case draws as the game does for other shaders, with no movie, or without YUVA")
{
	CHECK(!plan_bink_draw(value(shader::bink), true, k_yuva, k_all_loaded).change);
	CHECK(!plan_bink_draw(0, true, k_yuva, k_all_loaded).change);
	CHECK(!plan_bink_draw(3, true, k_yuva, k_all_loaded).change);
	// A drawable can come to the Bink case from its texture, with no movie (upstream checks pMovie too).
	CHECK(!plan_bink_draw(value(shader::flasher), false, k_yuva, k_all_loaded).change);
	// The YUVA shader did not load, so the Bink case set effect 0.
	CHECK(!plan_bink_draw(value(shader::flasher), true, 0, k_all_loaded).change);
}

TEST("the Bink case does not use an effect that did not load")
{
	CHECK(!plan_bink_draw(value(shader::flasher), true, k_yuva, {false, true, true}).change);
	CHECK(!plan_bink_draw(value(shader::flasher_add_color), true, k_yuva, {true, false, true}).change);
	CHECK(!plan_bink_draw(value(shader::outline), true, k_yuva, {true, true, false}).change);
}

TEST("LerpColor reads the color as the flasher cases of DoDraw do")
{
	const auto c = lerp_color(0xff804000);
	CHECK(c.r == 0.0f);
	CHECK(c.g == 64.0f / 255.0f);
	CHECK(c.b == 128.0f / 255.0f);
	CHECK(c.a == 1.0f);
}

TEST("the Bink rendering layout agrees with the Mac game")
{
	CHECK(k_drawable_shader == 0x98 && k_drawable_movie == 0x120 && k_mesh_texture == 0x30);
	CHECK(k_ext_outline_threshold == 0x20 && k_ext_step_size == 0x24 && k_ext_flash_color == 0x2c);
	CHECK(k_effect_record_size == 0xc58 && k_effect_record_slot == 0x14 && k_effect_count == 0x28);
	CHECK(static_cast<int>(effect::editor_outline) < static_cast<int>(k_effect_count));
	CHECK(std::strcmp(k_outline_bink_name + k_effect_name_prefix, "OutlineBink") == 0);
	CHECK(std::strcmp(k_editor_outline_name + k_effect_name_prefix, "EditorOutline") == 0);
	CHECK(k_probe_offset == 0x554);
	CHECK(sizeof(k_expected_instructions) / sizeof(k_expected_instructions[0]) == 18);
	// The probe site is one of the checked instructions.
	bool probe_checked = false;
	for (const auto& expected : k_expected_instructions)
	{
		probe_checked = probe_checked || (expected.symbol == k_do_draw && expected.offset == k_probe_offset);
	}
	CHECK(probe_checked);
}
