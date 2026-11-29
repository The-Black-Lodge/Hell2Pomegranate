// h2macos: borrowed from ReturnOfModdingBase src/lua/bindings/log.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#pragma once

#include "lua/sol_include.hpp"

namespace lua::log
{
	void bind(sol::state_view& state, sol::table& lua_ext);
}
