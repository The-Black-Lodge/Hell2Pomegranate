// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/hades/extent.hpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Hell2Pomegranate: only what extent.cpp ports (the unit move data isn't, see extent.cpp).
#pragma once

namespace lua::hades::extent
{
	extern bool g_draw_extents;
	extern bool g_draw_unit_extents;
	extern bool g_draw_projectile_extents;
	extern bool g_draw_obstacle_extents;
	extern bool g_draw_unit_ai_extent;

	// Hell2Pomegranate: the colours are kept for the menu, but the Mac does not draw with them yet (#121).
	extern unsigned int thing_color;
	extern unsigned int projectile_polygon_color;
	extern unsigned int projectile_ellipse_color;
	extern unsigned int unit_color;
	extern unsigned int unit_ai_vector_color;
	extern unsigned int unit_ai_target_color;

	extern void set_internal_debugdraw_config();

	void bind(sol::state_view &state, sol::table &lua_ext);
}
