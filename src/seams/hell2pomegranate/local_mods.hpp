// Hell2Pomegranate: loads mods in development from project folders (#107) and their lovely patch folders (#108).
// The rules: Hell2Pomegranate issues #107 and #108, and their comments. The scan and the path rules are pure
// functions where possible, so unit tests can check them without the game. The loader code is in
// src/borrowed/rom/lua/lua_manager.cpp (load_local_mods). The lovely init is in src/borrowed/h2m/hades2/lovely.cpp.
#pragma once

#include "lua/module_info.hpp" // big::module_info (the load path takes it by value)
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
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
	// 1. the scripts folder itself, when it holds a "lovely" subfolder or a lovely.toml file; lovely-lib reads both
	//    from the folder it gets, so a mod with only a lovely.toml also loads its patches;
	// 2. the source folder of a [[build.copy]] entry with target "./lovely".
	// A folder whose name is not "lovely" cannot be passed with the lovely-lib signature, so the scan logs a warning
	// and does not use it (the accepted limit). `warning` is empty when there is nothing to warn about.
	std::vector<std::filesystem::path> find_lovely_dirs(const std::filesystem::path& scripts_dir,
	                                                    const std::filesystem::path& root,
	                                                    const std::vector<copy_entry>& entries,
	                                                    std::string& warning);

	// The watch targets for one mod.
	// - folders: the scripts folder. It must exist. If it cannot be read, the snapshot has a problem.
	// - patch_paths: for every other folder that the lovely scan found, <dir>/lovely and <dir>/lovely.toml. These
	//   paths are always in the list, also when they do not exist yet. The snapshot treats a missing path or a link
	//   as empty, not as a problem. Thus a patch file that the author deletes or adds later is a change.
	// The watch never reads the rest of the project, such as .git, node_modules, or the build output.
	struct mod_watch_targets
	{
		std::vector<std::filesystem::path> folders;
		std::vector<std::filesystem::path> patch_paths;
	};

	mod_watch_targets watch_targets_for_mod(const std::filesystem::path& scripts_dir,
	                                        const std::vector<std::filesystem::path>& lovely_dirs);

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

	// One snapshot of the watch targets. The watcher thread takes snapshots and compares them.
	struct local_mod_watch
	{
		std::vector<watched_path> files;
		std::string problem; // set when a watched folder cannot be read; empty when it can
	};

	// Walks each folder recursively. A folder that is missing or cannot be read sets problem.
	// Each patch path is optional: a real file joins as one watched file, and a real folder is walked. A missing
	// path, a link, or another kind of entry adds nothing and is not a problem.
	local_mod_watch snapshot_local_mod_watch(const std::vector<std::filesystem::path>& folders,
	                                         const std::vector<std::filesystem::path>& patch_paths = {});

	// The snapshot of one mod's watch targets.
	local_mod_watch snapshot_local_mod_watch(const mod_watch_targets& targets);

	// The watcher generation. The game can make its Lua manager again, and each one starts a local mod watcher.
	// Each start takes a new generation. A watcher thread stops when its generation is not the current one, so
	// only the newest watcher acts on a change. Safe to call from any thread.
	unsigned long long start_watcher_generation();
	bool is_current_watcher_generation(unsigned long long generation);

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

	// The loader's replace rule (#107) as one pure step, so the tests can check it without the game: a local mod with
	// the same ID replaces the installed mod in the map; a new ID joins the map. Before the replace, the merge copies
	// the installed version number into the local copy's m_replaced_version (#111). Returns the replaced installed
	// IDs, in the installed order, for the log.
	std::vector<std::string> merge_local_mods_into_module_map(std::map<std::string, big::module_info>& module_map,
	                                                          const std::vector<local_mod>& local_mods);

	// True when the module info came from a local mod project (#111): the project root is set only for local mods.
	// The dev mode menu, the [local] tag, and the crash report lines use it. Pure.
	bool is_local_mod(const big::module_info& info);

	// The Mods menu label for a module (#111): the guid, plus " [local]" when the mod came from a local
	// mod project. Pure.
	std::string mod_menu_label(const std::string& guid, bool is_local);

	// One line of the crash report mod list (#111): the guid, the version, the " [local]" tag for a local
	// mod project, and the error count when it is not zero. Pure, and no project paths: a crash report can
	// be shared with other people.
	std::string crash_mod_line(const std::string& guid, const std::string& version, size_t error_count, bool is_local);

	// The installed mod folder names the lovely init must skip (#108): the folders under the installed plugins
	// folder that a local mod replaces, matched ASCII case-insensitively, sorted. Returns empty and never throws when
	// the plugins folder cannot be read, so a bad folder cannot stop the start.
	std::vector<std::string> replaced_installed_folder_names(const std::filesystem::path& plugins_path,
	                                                         const std::vector<local_mod>& local_mods);

	// ---- The dev data folder (#109) ----

	// The dev data folder of one mod: <dev_data_root>/<guid>. Pure.
	std::filesystem::path dev_data_folder(const std::filesystem::path& dev_data_root, const std::string& guid);

	// What ensure_dev_data_folder did. The result tells the loader what to log and whether the module info
	// gets the new data folder path.
	enum class dev_data_result
	{
		copied,            // the installed data folder is now copied into a new dev data folder
		already_exists,    // the dev data folder was there before; the copy stays as it is
		no_installed_data, // the installed data folder is missing, a file, or a link; an empty dev data folder was
		                   // made so the mod data paths stay the same on each start
		failed,            // the copy could not run; problem names the cause; the destination did not change
	};

	// Gives a local mod that replaces an installed mod a persistent writable data folder (#109):
	// <dev_data_root>/<guid>. The installed data folder is plugins_data/<guid>. Rules, from the issue:
	// - The copy runs only when the dev data folder does not exist. An existing copy is the mod's persistent
	//   state, so it is never overwritten or refreshed.
	// - The copy runs in a staging folder <dev_data_root>/.copying-<guid> and moves into place when it is
	//   complete, so a crash leaves no half copy at the destination. The loader deletes nothing. A failed copy
	//   leaves the staging folder, and `problem` names the cause. The dev removes the staging folder by hand.
	// - Links are never followed. A missing source, a file source, or a link source is no_installed_data, and an
	//   empty dev data folder is made so the mod data paths stay the same on each start. A link inside the
	//   source is skipped. A file or a link in the way of the destination is failed.
	// - Each file is an APFS clone when the disk permits it, and a normal copy when it does not (#122). Tests set
	//   allow_clone to false to check the normal copy.
	// - The log has a line with the file count and the size before the copy, and a line when it is done (#122).
	dev_data_result ensure_dev_data_folder(const std::filesystem::path& installed_data_folder,
	                                       const std::filesystem::path& dev_data_root,
	                                       const std::string& guid,
	                                       std::string& problem,
	                                       bool allow_clone = true);

	// The count of the files that one dev data copy cloned and copied (#122).
	struct dev_data_copy_stats
	{
		std::uintmax_t cloned = 0;
		std::uintmax_t copied = 0;
	};

	// The real files under a folder and their size in bytes (#122). Links are not followed and do not count, the
	// same as the copy. Never throws; an unreadable part counts as empty.
	struct data_tree_size
	{
		std::uintmax_t files = 0;
		std::uintmax_t bytes = 0;
	};
	data_tree_size measure_data_tree(const std::filesystem::path& folder);

	// A size for the log, with 1024 per step: "512 bytes", "1.5 KB", "5.1 GB". Pure.
	std::string format_data_size(std::uintmax_t bytes);

	// The cleanup warning (#109): the dev data folder names under dev_data_root that the local mod scan does not
	// know. Only real folders directly under the root count; the loader never follows links. Files, links, and
	// the loader's own staging names (names that start with '.') are skipped. The result is sorted. Returns empty
	// and never throws when the root cannot be read.
	std::vector<std::string> stale_dev_data_ids(const std::filesystem::path& dev_data_root,
	                                            const std::vector<local_mod>& local_mods);

	// ---- The data folders of the session (#117) ----

	// The data folder of one local mod. An empty folder means the default path, plugins_data/<guid>.
	struct data_folder_choice
	{
		std::string guid;
		std::filesystem::path folder;
	};

	// A data folder path in the form that the loader gives to the mod and the scans: lexically normal, with no
	// "." parts and no trailing separator. "a/./data/" becomes "a/data". Pure, never reads the disk.
	std::filesystem::path clean_data_folder(const std::filesystem::path& folder);

	// The folder names directly under the plugins folder that are folders. Follows links, like the installed-mod
	// scan in the loader (lua_manager.hpp), so a linked installed mod counts. Returns empty and never throws when
	// the folder cannot be read.
	std::set<std::string> installed_mod_folder_names(const std::filesystem::path& plugins_path);

	// Decides the data folder of each local mod, in the scan order, and writes one log line for each decision.
	// The rules (#107, #109):
	// - A project with a ./plugins_data entry uses that folder.
	// - A new local mod with no data entry uses the default path.
	// - A local mod that replaces an installed mod (its ID is in installed_guids) and has no data entry gets
	//   the dev data folder dev_data/<guid> (ensure_dev_data_folder). When dev_data_root is empty or the copy
	//   fails, it uses the default path, and a warning says that it writes into the installed mod folder.
	std::vector<data_folder_choice> choose_data_folders(const std::vector<local_mod>& local_mods,
	                                                    const std::set<std::string>& installed_guids,
	                                                    const std::filesystem::path& plugins_data_path,
	                                                    const std::filesystem::path& dev_data_root);

	// What the startup scans of plugins_data do in dev mode (#117). Pure.
	struct data_scan_plan
	{
		// The folders directly under plugins_data that the scans skip: the installed data of a replaced mod
		// whose local mod has its own data folder. The local data folder takes its place.
		std::set<std::string> skip_names;
		// The local data folders that the scans read, in the scan order of the local mods.
		std::vector<std::filesystem::path> local_roots;
	};
	data_scan_plan make_data_scan_plan(const std::vector<data_folder_choice>& choices);

	// True when path is folder or a path below it, compared as text. The next character after folder must be
	// '/' or the end, so "/a/Mod2" is not in "/a/Mod". For the #33 rule: an absolute path into a mod data folder
	// is used as it is. Pure.
	bool path_in_folder(std::string_view path, std::string_view folder);

	// ---- The session scan (one scan per game start, shared by the lovely init and the loader) ----

	// The scan result of this game session. The first call runs scan_local_mods with the given paths and stores the
	// result; later calls return the stored result without scanning, so the boot, the loader, and the hot reload
	// rebuild share one scan and the rebuild never walks the search folders again. Game thread only: the boot init,
	// the loader, and the rebuild all run on the game thread. A project folder added after the first call joins the
	// next game start, not this session, which matches the loader.
	const std::vector<local_mod>& session_local_mods(const std::vector<std::filesystem::path>& from_paths,
	                                                 const std::vector<std::filesystem::path>& exclude_paths);

	// Test only: clears the session scan cache, so the next session_local_mods call scans again.
	void reset_session_local_mods();
} // namespace h2_local_mods
