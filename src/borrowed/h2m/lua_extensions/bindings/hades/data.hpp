// h2macos: borrowed from Hell2Modding src/lua_extensions/bindings/hades/data.hpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE). Divergences are marked "h2macos:".
#pragma once

namespace lua::hades::data
{
	extern unsigned int get_hash_guid_from_string(std::string str);

	void bind(sol::state_view &state, sol::table &lua_ext);
}
