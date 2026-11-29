// h2macos: borrowed from Hell2Modding src/lua_extensions/bindings/discord.hpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE). Divergences are marked "h2macos:".
#pragma once

#include <lua/sol_include.hpp>

namespace lua::discord
{
	void bind(sol::table& state);
}
