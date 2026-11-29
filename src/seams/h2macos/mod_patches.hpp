// h2macos: Known mod patches (CONTEXT.md). A few mods check for Windows-only things (an .exe, a Windows folder
// layout) in their own Lua. For those, h2macos keeps a table of small text patches, each tied to one mod file, which
// are applied when that file is loaded through loadfile. A patch whose anchor text isn't found exactly once is not
// applied: the error is logged and the file loads unchanged, as it would on Windows.
#pragma once

#include <string>

namespace h2macos::mod_patches
{
	// If `path` (already a normalised Mod path) is a file with known patches, reads it, applies them and returns true
	// with the patched source in `out`. Returns false otherwise, including when a patch's anchor doesn't match.
	bool apply(const std::string& path, std::string& out);
} // namespace h2macos::mod_patches
