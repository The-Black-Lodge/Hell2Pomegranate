// Hell2Pomegranate: the dev mode config settings (#107). The settings live in config/Hell2Pomegranate-General.cfg,
// section [Developer] (#139): Enabled, IncludePaths and ExcludePaths. h2macmods reads and changes them there; the key
// names and section are the cross-repo contract (issue 107, "Cross-repo contract"). The path lists bind as one string and split on
// ';', because the config system binds scalar values only (issue 107, "Config").
#pragma once

#include <filesystem>
#include <vector>

namespace h2_dev_mode
{
	// Binds Enabled, IncludePaths and ExcludePaths in [Developer]. First it moves the 0.2.0 settings ([General] DevMode,
	// AutoImportLocalModsFromPaths, AutoImportLocalModsExcludePaths) to the new keys. Call it after
	// config::init_general().
	void init();

	// True when [Developer] Enabled is true. Reads the value on every call, because the file can change while the game runs.
	bool enabled();

	// The search folders (issue 107: each folder and all its subfolders are searched for thunderstore.toml).
	// Home expansion is done here; a path that is not absolute is skipped with a log line.
	std::vector<std::filesystem::path> include_paths();

	// The folders the search does not enter, or their subfolders. Same path rules as include_paths().
	std::vector<std::filesystem::path> exclude_paths();
} // namespace h2_dev_mode
