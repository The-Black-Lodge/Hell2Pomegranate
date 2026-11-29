// h2macos: borrowed from ReturnOfModdingBase src/lua/bindings/gui_element.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#pragma once

namespace lua::gui
{
	class gui_element
	{
	public:
		virtual void draw() = 0;
	};
} // namespace lua::gui
