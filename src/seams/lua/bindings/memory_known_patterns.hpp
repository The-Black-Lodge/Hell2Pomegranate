// Hell2Pomegranate: the known-pattern table behind rom.memory on macOS (#22, ADR 0003 as amended).
//
// Mods find game code with Windows x86 byte patterns, which can never match the arm64 binary. This table maps
// specific patterns that mods use to the same function in the Mac binary, found by symbol name, and holds
// hand-written Mac equivalents for specific mid-function hooks. Anything not in the table finds nothing.
#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace lua::memory::known_patterns
{
	// The Mac address of the function a known Windows pattern points at, or 0.
	uintptr_t find(const std::string& pattern);

	// Where the callback that a mod gives dynamic_hook_mid was defined.
	struct mid_hook_caller
	{
		std::string file; // full path, or empty if it isn't from a file
		int first_line = 0;
		int last_line  = 0;
	};

	// What an attempt to use a Mac equivalent did. error is empty only if it's in use.
	struct mid_hook_result
	{
		bool applied = false;
		std::string error;
	};

	// A Mac equivalent doesn't run the mod's callback, so it's only right for the exact callback it was written for.
	// That's checked with the whole file's SHA-256 and the lines the callback is on.
	struct known_mid_hook
	{
		const char* mac_symbol;
		uintptr_t windows_offset; // what the mod adds to the pattern's address
		const char* mod;          // plugins/<mod>/<file>
		const char* version;
		const char* file;
		const char* sha256;
		int first_line;
		int last_line;
		mid_hook_result (*apply)(uintptr_t mac_function);
	};

	// Uses the Mac equivalent of a mod's dynamic_hook_mid at `target`, if the table has one for this exact callback.
	// `target` must be a function found through find() plus the Windows offset the mod adds. If it can't be used,
	// the error says why, and the game's code doesn't change.
	mid_hook_result apply_mid_hook(const std::string& hook_name, uintptr_t target, const mid_hook_caller& caller);

	// The same, with a different table (for tests).
	mid_hook_result apply_mid_hook(std::span<const known_mid_hook> hooks, const std::string& hook_name, uintptr_t target, const mid_hook_caller& caller);

	// JSON support document for this release (#44). Built from the same pattern and mid-hook tables the loader uses,
	// plus the rom.memory function matrix. format is always 1.
	std::string support_document_json(const char* hell2pomegranate_version, const char* commit);
} // namespace lua::memory::known_patterns
