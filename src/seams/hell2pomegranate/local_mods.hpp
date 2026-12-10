// Hell2Pomegranate: loads mods in development from project folders (#107) and their lovely patch folders (#108).
// The rules: Hell2Pomegranate issues #107 and #108, and their comments. The scan and the path rules are pure
// functions where possible, so unit tests can check them without the game. The loader code is in
// src/borrowed/rom/lua/lua_manager.cpp (load_local_mods). The lovely init is in src/borrowed/h2m/hades2/lovely.cpp.
#pragma once

#include "lua/module_info.hpp" // big::module_info (the load path takes it by value)
#include <filesystem>
#include <string>
#include <vector>

namespace h2_local_mods
{
	// ---- thunderstore.toml rules (the issue: "Manifest" and "Source folders") ----

	struct copy_entry
	{
		std::string source; // relative to the folder of the thunderstore.toml
		std::string target; // for example "./plugins"
	};

	// One mod project folder, found by a thunderstore.toml file at its root.
	struct local_mod
	{
		std::filesystem::path root;           // the folder with the thunderstore.toml
		std::filesystem::path scripts_dir;    // from [[build.copy]]; it has main.lua
		std::filesystem::path data_dir;       // from the optional ./plugins_data entry; empty if none
		std::string guid;                     // namespace-name, the same shape as an installed mod folder
		std::vector<copy_entry> copy_entries; // the [[build.copy]] entries, for the lovely source folder
		std::vector<std::filesystem::path>
			lovely_dirs; // the folders to give lovely-lib (#108); each holds lovely.toml or lovely/
		big::module_info module_info{}; // the in-memory manifest, shaped like an installed mod's
	};

	// ---- Path list rules (the issue: "Path format") ----

	// The user's home folder: $HOME, or the user database when $HOME is not set.
	std::filesystem::path home_folder();

	// Expands a leading "~" or "~/" to the home folder. A "~" elsewhere is a normal character.
	std::filesystem::path expand_home(const std::filesystem::path& path);

	// Splits one config value on ';', trims each part, drops the empty ones. Keeps the order.
	std::vector<std::filesystem::path> split_path_list(const std::string& value);

	// True when the path is absolute after home expansion. The scan skips and logs the other paths.
	bool is_searchable(const std::filesystem::path& path);

	// True when path is inside one of the excluded folders (the folder itself or a subfolder).
	bool is_excluded(const std::filesystem::path& path, const std::vector<std::filesystem::path>& excludes);

	// Reads one thunderstore.toml file. Returns false when the file cannot be read or parsed. `problem` names the
	// cause for the log. Returns false for a missing namespace or name too.
	bool parse_thunderstore_toml(const std::filesystem::path& toml_path, local_mod& mod, std::string& problem);

	// Finds the scripts folder from the [[build.copy]] entries. Rules, in order:
	// the entry with target "./plugins"; else the entries with target "./" that have main.lua; else the first "./"
	// entry; else nothing. `target` is what the entry said, so the caller can log it.
	std::filesystem::path find_scripts_dir(const std::filesystem::path& root,
	                                       const std::vector<copy_entry>& entries,
	                                       std::string& target);

	// Finds the data folder: the entry with target "./plugins_data". Empty when there is none.
	std::filesystem::path find_data_dir(const std::filesystem::path& root, const std::vector<copy_entry>& entries);

	// The lovely patch folders to give lovely-lib (#108), in the decision's order:
	// 1. <scripts folder>/lovely (its files and its lovely.toml), when that folder exists;
	// 2. the source folder of a [[build.copy]] entry with target "./lovely".
	// A folder whose name is not "lovely" cannot be passed with the lovely-lib signature, so the scan logs a warning
	// and does not use it (the accepted limit). `warning` is empty when there is nothing to warn about.
	std::vector<std::filesystem::path> find_lovely_dirs(const std::filesystem::path& scripts_dir,
	                                                    const std::filesystem::path& root,
	                                                    const std::vector<copy_entry>& entries,
	                                                    std::string& warning);

	// ---- The scan ----

	// Searches each from path (and its subfolders) for thunderstore.toml files. Skips the excluded paths, links,
	// and folders that a scan already took. Skips a second project folder with a mod ID the scan already took, with
	// a log line. Skips a mod with no main.lua or a bad toml file, with a log line that gives the path and the
	// cause. Logs and skips a path that is not absolute. Sorts the result by mod ID at the end. The replace rule for
	// an installed mod with the same ID belongs to the loader (lua_manager.cpp load_local_mods), not the scan.
	std::vector<local_mod> scan_local_mods(const std::vector<std::filesystem::path>& from_paths,
	                                       const std::vector<std::filesystem::path>& exclude_paths);

	// ---- Hot reload watching (the issue: "Hot reload") ----

	struct watched_path
	{
		std::filesystem::path path;
		std::string name; // the file name only
		std::filesystem::file_time_type written;
	};

	// One snapshot of the watched folders. The watcher thread takes snapshots. The game thread compares them.
	struct local_mod_watch
	{
		std::vector<watched_path> files;
		std::string problem; // set when a watched folder cannot be read; empty when it can
	};

	local_mod_watch snapshot_local_mod_watch(const std::vector<std::filesystem::path>& folders);

	// Compares two snapshots. Returns false when the folder state cannot be read (problem names the cause).
	// Sets lua_changed and lovely_changed and lists the changed file names for the log.
	bool compare_local_mod_watch(const local_mod_watch& before,
	                             const local_mod_watch& after,
	                             bool& lua_changed,
	                             bool& lovely_changed,
	                             std::vector<std::string>& changed_names);

	// ---- The mod folder ID rules (lua_manager.cpp get_module_info) ----

	// The ASCII lowercase of a name, for the skip name matching (#108, ASCII case-insensitive rule).
	std::string lowercase_ascii(const std::string& name);

	// True when the folder name is a mod folder ID: one '-' and no empty part.
	bool is_valid_mod_guid(const std::string& name);

	// The replace rule (#107): a local mod replaces an installed mod with the same ID. Returns the installed mod IDs
	// that the local mods replace, in the installed order. The loader uses this to skip those installed mods and their
	// plugins/<guid>/lovely folders (#108). Pure, so the tests can check it without the game.
	std::vector<std::string> replaced_installed_guids(const std::vector<std::string>& installed_guids,
	                                                   const std::vector<local_mod>& local_mods);
} // namespace h2_local_mods
