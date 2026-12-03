// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/hades/extent.hpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Hell2Pomegranate: only what extent.cpp ports (the per-type flags, colours and unit move data
// aren't, see extent.cpp).
#pragma once

namespace lua::hades::extent
{
	extern bool g_draw_extents;

	extern void set_internal_debugdraw_config();

	void bind(sol::state_view &state, sol::table &lua_ext);
}
