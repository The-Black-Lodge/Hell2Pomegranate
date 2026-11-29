// h2macos: borrowed from Hell2Modding src/lua_extensions/bindings/gui_ext.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE). Divergences are marked "h2macos:".
#include "gui_ext.hpp"

// h2macos: no gui/gui.hpp; the overlay (src/core/frame.mm) owns the open state.
#include "overlay.h"

#include <lua/bindings/gui.hpp>

namespace lua::gui_ext
{
	static bool is_open()
	{
		return h2_gui_is_open(); // h2macos: the overlay instead of big::g_gui
	}

	static void toggle()
	{
		h2_gui_toggle(); // h2macos: the overlay instead of big::g_gui
	}

	void bind(sol::table& state)
	{
		lua::gui::g_on_is_open = is_open;
		lua::gui::g_on_toggle  = toggle;
	}
} // namespace lua::gui_ext
