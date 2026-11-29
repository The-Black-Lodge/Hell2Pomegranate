// h2macos: the known-pattern table behind rom.memory on macOS (#22, ADR 0003 as amended).
//
// Mods find game code with Windows x86 byte patterns, which can never match the arm64 binary. This table maps
// specific patterns that mods use to the same function in the Mac binary, found by symbol name, and holds
// hand-written Mac equivalents for specific mid-function hooks. Anything not in the table finds nothing.
#pragma once

#include <cstdint>
#include <string>

namespace lua::memory::known_patterns
{
	// The Mac address of the function a known Windows pattern points at, or 0.
	uintptr_t find(const std::string& pattern);

	// Applies the Mac equivalent of a mod's dynamic_hook_mid at `target`, if the table has one: target must be
	// a function found through find() plus the Windows offset the mod adds. Returns false if there is none.
	bool apply_mid_hook(const std::string& hook_name, uintptr_t target);
} // namespace lua::memory::known_patterns
