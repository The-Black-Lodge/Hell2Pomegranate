// h2macos: borrowed from ReturnOfModdingBase src/lua/bindings/raw_imgui_callback.cpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#include "raw_imgui_callback.hpp"

namespace lua::gui
{
	raw_imgui_callback::raw_imgui_callback(sol::protected_function callback) :
	    m_callback(callback)
	{
	}

	void raw_imgui_callback::draw()
	{
		m_callback();
	}
} // namespace lua::gui
