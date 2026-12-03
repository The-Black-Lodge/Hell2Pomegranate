// Hell2Pomegranate platform seam for ReturnOfModdingBase src/lua/bindings/memory.hpp @ 693360501a.
// rom.memory is an Unsupported API on macOS (ADR 0003): upstream's is x86-64 code generation and patching.
#pragma once

#include "lua/sol_include.hpp"

namespace lua::memory
{
	void bind(sol::table& state);

	// Hell2Pomegranate: drops every dynamic_hook Lua callback (the hooks stay installed and pass calls through). Called while
	// the game's Lua state is closing (lua_manager_extension delete_everything, on a save load and at quit), when the
	// callbacks' references can still be released. Upstream keeps them in the mods' module data, destroyed there too.
	void release_dynamic_hook_callbacks();
} // namespace lua::memory
