// Tests for the per-type filter and the colour helpers of the Debug Draw menu (#121).
#include "test.hpp"

#include "hell2pomegranate/extent_filter.hpp"

using namespace h2test;
using namespace h2_extent;

TEST("the Debug Draw type of each Rtti type (#121)")
{
	CHECK(kind_of(0x111) == thing_kind::unit);
	CHECK(kind_of(0x200111) == thing_kind::unit); // PlayerUnit
	for (std::uint32_t projectile : {0x211u, 0x611u, 0xA11u, 0x1211u, 0x2211u, 0x4211u})
	{
		CHECK_FOR(kind_of(projectile) == thing_kind::projectile, std::to_string(projectile));
	}
	CHECK(kind_of(0x11) == thing_kind::other); // Thing
	CHECK(kind_of(0x91) == thing_kind::other); // Obstacle
	CHECK(kind_of(0x21) == thing_kind::other); // Animation
}

TEST("each Debug Draw item filters only its own type (#121)")
{
	const filters all;
	CHECK(should_draw(0x111, all) && should_draw(0x211, all) && should_draw(0x91, all));

	const filters no_units{true, true, false};
	CHECK(!should_draw(0x111, no_units));
	CHECK(!should_draw(0x200111, no_units));
	CHECK(should_draw(0x211, no_units));
	CHECK(should_draw(0x91, no_units));

	const filters no_projectiles{true, false, true};
	CHECK(!should_draw(0x611, no_projectiles));
	CHECK(should_draw(0x111, no_projectiles));

	const filters no_obstacles{false, true, true};
	CHECK(!should_draw(0x91, no_obstacles));
	CHECK(!should_draw(0x11, no_obstacles));
	CHECK(should_draw(0x111, no_obstacles));

	CHECK(!should_draw(0x111, filters{false, false, false}));
}

TEST("the Debug Draw colour helpers (#121)")
{
	float rgb[3];
	sgg_color_to_imgui(0xFF0000FF, rgb); // red: red is the low byte
	CHECK(rgb[0] == 1.0f && rgb[1] == 0.0f && rgb[2] == 0.0f);
	sgg_color_to_imgui(0xFFFFFF00, rgb); // cyan
	CHECK(rgb[0] == 0.0f && rgb[1] == 1.0f && rgb[2] == 1.0f);

	// Every value goes to ImGui and back with no change, and the alpha stays.
	for (std::uint32_t value = 0; value < 256; ++value)
	{
		const std::uint32_t color = 0x80000000u | value | ((255 - value) << 8) | (value << 16);
		sgg_color_to_imgui(color, rgb);
		CHECK_FOR(imgui_to_sgg_color(rgb, color) == color, std::to_string(value));
	}

	const float out_of_range[3] = {-1.0f, 2.0f, 0.5f};
	CHECK(imgui_to_sgg_color(out_of_range, 0xFF000000) == (0xFF000000u | (255u << 8) | (128u << 16)));
}
