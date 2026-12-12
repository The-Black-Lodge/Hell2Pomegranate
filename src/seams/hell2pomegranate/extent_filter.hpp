// The per-type filter and the colour helpers of the Debug Draw menu (#121). Pure, so the unit tests can use it.
// Modelled on Hell2Modding src/lua_extensions/bindings/hades/extent.cpp:134-235 and src/gui/gui.cpp:189-201
// @ a800697.
#pragma once

#include <cstdint>

namespace h2_extent
{
	// sgg::Rtti::Type values. Checked in the Mac binary (build 1.143476): Obstacle::Obstacle passes 0x91 to
	// Thing::Thing(Rtti::Type), the Unit constructors pass 0x111, and the Projectile constructors pass 0x211 and
	// the subtypes 0x611, 0xA11, 0x1211, 0x2211 and 0x4211. These are the same values as on Windows.
	constexpr std::uint32_t k_type_unit       = 0x111;
	constexpr std::uint32_t k_type_projectile = 0x211;

	// Hell2Modding type_check: a subtype has all the bits of its base type.
	constexpr bool type_is(std::uint32_t type, std::uint32_t base)
	{
		return (type & base) == base;
	}

	enum class thing_kind
	{
		projectile,
		unit,
		other, // obstacles and other things; the "Draw Obstacle Extents" item
	};

	constexpr thing_kind kind_of(std::uint32_t type)
	{
		if (type_is(type, k_type_projectile))
		{
			return thing_kind::projectile;
		}
		if (type_is(type, k_type_unit))
		{
			return thing_kind::unit;
		}
		return thing_kind::other;
	}

	struct filters
	{
		bool obstacle   = true;
		bool projectile = true;
		bool unit       = true;
	};

	// Hell2Pomegranate: each type follows only its own item. In Hell2Modding a unit or a projectile whose item is
	// off falls through to the obstacle branch, so it still draws when "Draw Obstacle Extents" is on.
	constexpr bool should_draw(std::uint32_t type, const filters& on)
	{
		switch (kind_of(type))
		{
		case thing_kind::projectile:
			return on.projectile;
		case thing_kind::unit:
			return on.unit;
		case thing_kind::other:
			return on.obstacle;
		}
		return false;
	}

	// sgg::Color as a 32-bit value: red in bits 0-7, green in 8-15, blue in 16-23, alpha in 24-31. The ImGui
	// colour is 3 floats from 0 to 1. The alpha stays as it is.
	inline void sgg_color_to_imgui(std::uint32_t color, float out[3])
	{
		out[0] = static_cast<float>(color & 0xFF) / 255.0f;
		out[1] = static_cast<float>((color >> 8) & 0xFF) / 255.0f;
		out[2] = static_cast<float>((color >> 16) & 0xFF) / 255.0f;
	}

	// Hell2Modding truncates (value * 255). This rounds, so that a colour that goes to ImGui and back does not
	// change. Values out of 0 to 1 are clamped.
	inline std::uint32_t imgui_to_sgg_color(const float in[3], std::uint32_t old_color)
	{
		const auto byte = [](float value) -> std::uint32_t
		{
			if (!(value > 0.0f)) // also NaN
			{
				return 0;
			}
			if (value >= 1.0f)
			{
				return 255;
			}
			return static_cast<std::uint32_t>(value * 255.0f + 0.5f);
		};
		return (old_color & 0xFF000000u) | byte(in[0]) | (byte(in[1]) << 8) | (byte(in[2]) << 16);
	}
} // namespace h2_extent
