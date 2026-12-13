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

	// Each "\n" becomes a new "## " comment line in the file. h2macmods writes the same text when it adds the settings
	// (h2macmods lib/profiles.pl), so change both together.
	const char* const k_dev_mode_description =
	    "Set to true to load mods in development from your own folders.\n"
	    "The loader searches the folders in AutoImportLocalModsFromPaths for mod projects.\n"
	    "A change to this setting starts when the game starts again.\n"
	    "h2macmods reads and changes this setting.";
	const char* const k_from_paths_description =
	    "The folders to search for mod projects. A mod project is a folder with a thunderstore.toml file.\n"
	    "The search includes all subfolders. Separate the paths with ';'.\n"
	    "Each path must be absolute or start with ~ (your home folder). The loader skips other paths.\n"
	    "Example: ~/repos;~/mods";
	const char* const k_exclude_paths_description =
	    "The folders that the search skips, with their subfolders.\n"
	    "Use the same format as AutoImportLocalModsFromPaths.\n"
	    "Example: ~/repos/old-mods";

	void init()
	{
		g_dev_mode = big::config::general->bind("General", "DevMode", false, k_dev_mode_description);
		g_from_paths = big::config::general->bind("General", "AutoImportLocalModsFromPaths", std::string{}, k_from_paths_description);
		g_exclude_paths = big::config::general->bind("General", "AutoImportLocalModsExcludePaths", std::string{}, k_exclude_paths_description);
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
