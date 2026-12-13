// Hell2Pomegranate: the dev mode config settings (#107, #139). See dev_mode.hpp.
#include "config/config.hpp"
#include "hell2pomegranate/dev_mode.hpp"

#include "hell2pomegranate/local_mods.hpp"

#include "logger/logger.hpp" // LOGF, like the other seam files

namespace h2_dev_mode
{
	namespace
	{
		toml_v2::config_file::config_entry<bool>* g_dev_mode = nullptr;
		toml_v2::config_file::config_entry<std::string>* g_include_paths = nullptr;
		toml_v2::config_file::config_entry<std::string>* g_exclude_paths = nullptr;
	} // namespace

	const char* const k_section = "Developer";

	// Each "\n" becomes a new "## " comment line in the file. h2macmods writes the same text when it adds the settings
	// (h2macmods lib/profiles.pl), so change both together.
	const char* const k_dev_mode_description =
	    "Set to true to load mods in development from your own folders.\n"
	    "The loader searches the folders in IncludePaths for mod projects.\n"
	    "A change to this setting starts when the game starts again.\n"
	    "h2macmods reads and changes this setting.";
	const char* const k_include_paths_description =
	    "The folders to search for mod projects. A mod project is a folder with a thunderstore.toml file.\n"
	    "The search includes all subfolders. Separate the paths with ';'.\n"
	    "Each path must be absolute or start with ~ (your home folder). The loader skips other paths.\n"
	    "Example: ~/repos;~/mods";
	const char* const k_exclude_paths_description =
	    "The folders that the search skips, with their subfolders.\n"
	    "Use the same format as IncludePaths.\n"
	    "Example: ~/repos/old-mods";

	// Version 0.2.0 kept the settings in [General] with longer names (#139). The config file keeps a key that no code
	// binds in m_orphaned_entries, and bind() takes its value from there. So before the bind calls, give each old
	// value to the new key, if the file does not have the new key, and drop the old key. The next save writes the file
	// without the old keys.
	static void move_old_settings(toml_v2::config_file& file)
	{
		const std::pair<const char*, const char*> renames[] = {
		    {"DevMode", "Enabled"},
		    {"AutoImportLocalModsFromPaths", "IncludePaths"},
		    {"AutoImportLocalModsExcludePaths", "ExcludePaths"},
		};
		for (const auto& [old_key, new_key] : renames)
		{
			auto& orphans = file.m_orphaned_entries;
			const auto old_entry = orphans.find(toml_v2::config_definition("General", old_key));
			if (old_entry == orphans.end())
			{
				continue;
			}
			toml_v2::config_definition new_definition(k_section, new_key);
			if (!orphans.contains(new_definition) && !file.contains(new_definition))
			{
				orphans.emplace(new_definition, old_entry->second);
				LOGF(INFO, "Moved the dev mode setting [General] {} to [{}] {}.", old_key, k_section, new_key);
			}
			else
			{
				LOGF(INFO, "Removed the old dev mode setting [General] {}. [{}] {} is already set.", old_key, k_section, new_key);
			}
			orphans.erase(old_entry);
		}
	}

	void init()
	{
		auto& file = *big::config::general;
		move_old_settings(file);
		g_dev_mode      = file.bind(k_section, "Enabled", false, k_dev_mode_description);
		g_include_paths = file.bind(k_section, "IncludePaths", std::string{}, k_include_paths_description);
		g_exclude_paths = file.bind(k_section, "ExcludePaths", std::string{}, k_exclude_paths_description);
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

	std::vector<std::filesystem::path> include_paths()
	{
		return read_list(g_include_paths);
	}

	std::vector<std::filesystem::path> exclude_paths()
	{
		return read_list(g_exclude_paths);
	}
} // namespace h2_dev_mode
