// Hell2Pomegranate: the data folders of the game session (#117). The startup scans of plugins_data run at boot
// (rom_glue.cpp h2_init_plugin_files), before the Lua loader. Both need the same data folder for each local mod,
// so the decision runs one time, at the first call, and both share the result. Not in the test build: it reads
// the folders from g_file_manager. The rules are the pure functions in local_mods.hpp.
#pragma once

#include "hell2pomegranate/local_mods.hpp"

#include <vector>

namespace h2_dev_data
{
	struct session
	{
		std::vector<h2_local_mods::data_folder_choice> choices; // one for each local mod, in the scan order
		h2_local_mods::data_scan_plan plan;                     // what the startup scans skip and add
	};

	// The first call decides the data folders, makes the dev data folders, and writes the log lines. Later calls
	// return the same result. Empty when dev mode is off. Never throws.
	const session& current();
} // namespace h2_dev_data
