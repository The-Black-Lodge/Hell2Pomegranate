// Hell2Pomegranate: the dev mode config settings (#107). The settings live in config/Hell2Pomegranate-General.cfg,
// section [General], with PascalCase key names. h2macmods reads and changes DevMode there; the key name and section
// are the cross-repo contract (issue 107, "Cross-repo contract"). The path lists bind as one string and split on
// ';', because the config system binds scalar values only (issue 107, "Config").
#pragma once

#include <filesystem>
#include <vector>

namespace h2_dev_mode
{
	// Binds DevMode, AutoImportLocalModsFromPaths and AutoImportLocalModsExcludePaths. Call it after
	// config::init_general().
	void init();

	// True when DevMode is true. Reads the value on every call, because the file can change while the game runs.
	bool enabled();

	// The search folders (issue 107: each folder and all its subfolders are searched for thunderstore.toml).
	// Home expansion is done here; a path that is not absolute is skipped with a log line.
	std::vector<std::filesystem::path> from_paths();

	// The folders the search does not enter, or their subfolders. Same path rules as from_paths().
	std::vector<std::filesystem::path> exclude_paths();
} // namespace h2_dev_mode
