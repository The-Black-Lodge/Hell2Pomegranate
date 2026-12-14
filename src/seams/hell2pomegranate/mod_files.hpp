// Hell2Pomegranate: rules for the mod file redirect and the file list in src/borrowed/h2m/hades2/plugin_files.cpp. They are
// separate functions, so the unit tests can use them without the game.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <vector>

#include "hell2pomegranate/local_mods.hpp"

namespace h2_mod_files
{
	enum class full_path_kind
	{
		not_mod_path, // not a full path, or not in a mod data folder
		there,        // the file is there: use the path as it is (#33)
		missing,      // nothing is at this path: search for the file by its name (#144)
	};

	// Examines a path that the game joins to a base folder. mod_roots are the data folders that can have mod files.
	inline full_path_kind check_full_path(const char* path, const std::vector<std::string>& mod_roots)
	{
		if (!path || path[0] != '/')
		{
			return full_path_kind::not_mod_path;
		}
		for (const auto& root : mod_roots)
		{
			if (!root.empty() && h2_local_mods::path_in_folder(path, root))
			{
				std::error_code ec;
				return std::filesystem::exists(path, ec) ? full_path_kind::there : full_path_kind::missing;
			}
		}
		return full_path_kind::not_mod_path;
	}

	// The names of the mod files that a file list of the game does not have (#145). A list entry can be a name or a full
	// path, because the redirect changes the entry of a replaced game file to the full path of the mod file. Thus this
	// compares only the last part of each entry. mod_files has the file name of each mod file as its key.
	template<typename Map>
	std::vector<std::string> names_not_in_list(const std::vector<std::string_view>& list, const Map& mod_files)
	{
		std::unordered_set<std::string_view> listed;
		for (const auto entry : list)
		{
			const auto slash = entry.rfind('/');
			listed.insert(slash == std::string_view::npos ? entry : entry.substr(slash + 1));
		}
		std::vector<std::string> names;
		for (const auto& [name, path] : mod_files)
		{
			if (!listed.contains(name))
			{
				names.push_back(name);
			}
		}
		return names;
	}
} // namespace h2_mod_files
