// Hell2Pomegranate: Mod path handling (ADR 0003, CONTEXT.md "Mod path"). Mods are written on Windows and pass paths with
// '\' separators; on macOS '\' is an ordinary filename character, so every path a mod hands the loader is
// normalised to '/' first.
#pragma once

#include <algorithm>
#include <string>

inline std::string h2_mod_path(std::string path)
{
	std::replace(path.begin(), path.end(), '\\', '/');
	return path;
}
