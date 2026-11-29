// h2macos: borrowed from ReturnOfModdingBase src/lua/bindings/toml_v2/toml_lua_v2.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#pragma once

#include <lua/lua_module.hpp>

namespace lua::toml_lua_v2
{
	void bind(sol::table& state);
}
