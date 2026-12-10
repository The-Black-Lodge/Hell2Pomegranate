// Hell2Pomegranate: the dev mode config settings (#107). See dev_mode.hpp.
#include "config/config.hpp"
#include "hell2pomegranate/dev_mode.hpp"

#include "hell2pomegranate/local_mods.hpp"

#include "logger/logger.hpp" // LOGF, like the other seam files

namespace h2_dev_mode
{
	namespace
	{
		toml_v2::config_file::config_entry<bool>* g_dev_mode = nullptr;
		toml_v2::config_file::config_entry<std::string>* g_from_paths = nullptr;
		toml_v2::config_file::config_entry<std::string>* g_exclude_paths = nullptr;
	} // namespace

	void init()
	{
		g_dev_mode = big::config::general->bind("General",
		                                        "DevMode",
		                                        false,
		                                        "Loads mods in development from the project folders of AutoImportLocalModsFromPaths. "
		                                        "Off by default. h2macmods reads and changes this setting.");
		g_from_paths = big::config::general->bind("General",
		                                          "AutoImportLocalModsFromPaths",
		                                          std::string{},
		                                          "Folder paths to search for thunderstore.toml files, separated by ';'. "
		                                          "A path that starts with ~ starts in the home folder. Paths that are not "
		                                          "absolute are skipped.");
		g_exclude_paths = big::config::general->bind("General",
		                                             "AutoImportLocalModsExcludePaths",
		                                             std::string{},
		                                             "Folder paths the search does not enter, or their subfolders. Same format "
		                                             "as AutoImportLocalModsFromPaths.");
	}

	bool enabled()
	{
		return g_dev_mode && g_dev_mode->get_value();
	}

	static std::vector<std::filesystem::path> read_list(toml_v2::config_file::config_entry<std::string>* entry)
	{
		std::vector<std::filesystem::path> paths;
		if (!entry)
		{
			return paths;
		}
		for (const auto& path : h2_local_mods::split_path_list(entry->get_value()))
		{
			const auto expanded = h2_local_mods::expand_home(path);
			if (expanded.empty() || !expanded.is_absolute())
			{
				LOGF(WARNING, "Dev mode path \"{}\" is not absolute. Skipping it.", path.string());
				continue;
			}
			paths.push_back(expanded);
		}
		return paths;
	}

	std::vector<std::filesystem::path> from_paths()
	{
		return read_list(g_from_paths);
	}

	std::vector<std::filesystem::path> exclude_paths()
	{
		return read_list(g_exclude_paths);
	}
} // namespace h2_dev_mode
