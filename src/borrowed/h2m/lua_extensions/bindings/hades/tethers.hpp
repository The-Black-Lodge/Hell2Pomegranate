// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/hades/tethers.hpp @ a800697
// (MIT, see src/borrowed/h2m/LICENSE). The implementation is in tethers.cpp at the same pin.
#pragma once

namespace lua::hades::tethers
{
	void bind(sol::state_view &state, sol::table &lua_ext);
}
