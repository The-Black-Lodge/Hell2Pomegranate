// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/lua/bindings/raw_imgui_callback.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once
#include "gui_element.hpp"
#include "lua/sol_include.hpp"

namespace lua::gui
{
	class raw_imgui_callback : public gui_element
	{
		sol::protected_function m_callback;

	public:
		raw_imgui_callback(sol::protected_function callback);

		void draw() override;
	};
} // namespace lua::gui
