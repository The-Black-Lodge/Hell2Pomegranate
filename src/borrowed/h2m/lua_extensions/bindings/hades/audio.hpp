// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/hades/audio.hpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE).
#pragma once

namespace lua::hades::audio
{
	void init();
	void bind(sol::table& state);
}
