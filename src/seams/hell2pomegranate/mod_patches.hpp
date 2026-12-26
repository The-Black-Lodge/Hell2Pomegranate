// Hell2Pomegranate: Known mod patches (h2-workspace notes/hell2pomegranate/CONTEXT.md). A few mods check for Windows-only things (an .exe, a Windows folder
// layout) in their own Lua. For those, Hell2Pomegranate keeps a table of small text patches, each tied to one mod file, which
// are applied when that file is loaded through loadfile. A patch whose anchor text isn't found exactly once is not
// applied: the error is logged and the file loads unchanged, as it would on Windows. A file can have more than one patch.
// Then it loads unchanged unless all of them apply.
//
// A patch can use private functions of Hell2Pomegranate. They are not part of the rom API: only the patched file gets
// them, as the local `hell2pomegranate` (see load).
#pragma once

#include <string>

struct lua_State;
struct luaL_Reg;

namespace hell2pomegranate::mod_patches
{
	// If `path` (already a normalised Mod path) is a file with known patches, reads it, applies them and returns true
	// with the patched source in `out`. Returns false otherwise, including when a patch's anchor doesn't match.
	bool apply(const std::string& path, std::string& out);

	// The private functions for patches that name `name`. `functions` ends with {nullptr, nullptr} and must stay valid.
	void register_private(const char* name, const luaL_Reg* functions);

	// loadfile for a patched file. If `path` has no patch that applies, returns -1 and pushes nothing. Otherwise pushes
	// the chunk (1) or nil and a message (2), as loadfile does, and returns that count. `env_index` is the absolute stack
	// index of the environment, or 0 for none. With private functions, the patched source is compiled as
	//   local hell2pomegranate = ...; return function(...) <source>
	//   end
	// and the outer chunk is called with a table of the functions, so the result is a function that sees them as a
	// local. The first line stays line 1.
	int load(lua_State* L, const std::string& path, const char* mode, int env_index);
} // namespace hell2pomegranate::mod_patches
