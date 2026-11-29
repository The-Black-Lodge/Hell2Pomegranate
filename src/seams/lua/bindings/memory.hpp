// h2macos platform seam for ReturnOfModdingBase src/lua/bindings/memory.hpp @ 693360501a.
// rom.memory is an Unsupported API on macOS (ADR 0003): upstream's is x86-64 code generation and patching.
#pragma once

#include "lua/sol_include.hpp"

namespace lua::memory
{
	void bind(sol::table& state);
} // namespace lua::memory
