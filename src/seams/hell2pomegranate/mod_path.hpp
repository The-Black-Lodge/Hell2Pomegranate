// Hell2Pomegranate: Mod path handling (ADR 0003, h2-workspace notes/hell2pomegranate/CONTEXT.md "Mod path"). Mods are written on Windows and pass paths with
// '\' separators; on macOS '\' is an ordinary filename character, so every path a mod hands the loader is
// normalised to '/' first.
//
// Hell2Pomegranate: the data path redirect (#117). In dev mode, a local mod can have a data folder out of
// plugins_data: the ./plugins_data entry of its project, or its dev data folder. A mod that builds the path
// rom.paths.plugins_data()/<guid> must find the same folder as _PLUGIN.plugins_data_mod_folder_path. So a path in
// plugins_data/<guid> changes to the same path in the data folder of the local mod. The redirects are set one time
// at boot (dev_data_session.cpp), before the Lua state starts, and do not change after that.
#pragma once

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// One redirect: a path in from (plugins_data/<guid>) changes to the same path in to (the local data folder).
struct h2_data_redirect
{
	std::string from;
	std::string to;
};

// The redirects of the session. Empty when dev mode is off or no local mod has its own data folder.
inline std::vector<h2_data_redirect>& h2_data_redirects()
{
	static std::vector<h2_data_redirect> redirects;
	return redirects;
}

// Applies the first redirect whose folder holds path. The path must be absolute and use '/'. The match is the
// folder or a path below it ("<from>2" is a different folder). "." and ".." parts are removed first, as text, so
// "<from>/../Other" does not change. Never reads the disk. A path that matches no redirect does not change.
inline std::string h2_apply_data_redirects(const std::string& path, const std::vector<h2_data_redirect>& redirects)
{
	if (redirects.empty() || path.empty() || path[0] != '/')
	{
		return path;
	}
	// Most paths have no "." parts, so they skip the normalization (this runs for each Lua file call in dev mode).
	const std::string normal =
	    path.find("/.") == std::string::npos ? path : std::filesystem::path(path).lexically_normal().generic_string();
	for (const auto& redirect : redirects)
	{
		const std::string_view from = redirect.from;
		if (from.empty() || !std::string_view(normal).starts_with(from))
		{
			continue;
		}
		if (normal.size() == from.size())
		{
			return redirect.to;
		}
		if (normal[from.size()] == '/')
		{
			return redirect.to + normal.substr(from.size());
		}
	}
	return path;
}

inline std::string h2_mod_path(std::string path)
{
	std::replace(path.begin(), path.end(), '\\', '/');
	return h2_apply_data_redirects(path, h2_data_redirects()); // Hell2Pomegranate: #117
}
