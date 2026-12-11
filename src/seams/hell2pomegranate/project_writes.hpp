// Hell2Pomegranate: the project folder write warning (#116). In dev mode, a local mod reads its data from its project
// folder (the ./plugins_data entry), so a mod can also write there with the Lua API. The decision in #116: allow the
// write, and write a warning in the log. The loader itself never writes into a project folder.
//
// The check is lexical. It does not read the disk and it never follows links, so a write through a link into a
// project folder gives no warning. This is a known limit.
#pragma once

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace h2_project_writes
{
	// One project folder of the session scan, with the mod ID of its local mod.
	struct project
	{
		std::string guid;
		std::filesystem::path root;
	};

	// True when target is root or a path below root. Lexical: both paths are made absolute (relative to the
	// current folder) and normalized, so "a/./b" and "a/x/../b" are the same path. ASCII letters compare without
	// case, as on the default macOS disk format (the rule of #108). Never reads the disk, never follows links.
	// An empty root or an empty target is false.
	bool is_inside(const std::filesystem::path& root, const std::filesystem::path& target);

	// True when an io.open mode string opens a file for writing: it has 'w', 'a', or '+'. "r", "rb", and an
	// empty mode are read modes.
	bool is_write_mode(std::string_view mode);

	// What note() found for one write.
	struct report
	{
		std::string guid;           // the local mod that owns the project folder
		std::filesystem::path root; // that project folder
		bool first = false;         // the first write into this project folder in this session
	};

	// The project folders of the session and the folders that already had a write. Thread safe.
	class tracker
	{
	public:
		// Replaces the project folders. The record of earlier writes stays: a Lua state reload (a save load) runs
		// the scan again, and the warning comes one time in each game session, not one time in each load.
		void set_projects(std::vector<project> projects);

		// Checks one write target. Returns empty when the target is in no project folder. A project folder
		// inside another project folder is not possible (the scan stops at a project folder), so the first
		// match is the only match.
		std::optional<report> note(const std::filesystem::path& target);

	private:
		std::mutex m_mutex;
		std::vector<project> m_projects;
		std::vector<std::filesystem::path> m_warned;
	};

	// The tracker of the game session. load_local_mods sets its project folders.
	tracker& session_tracker();

	// Checks one write by a Lua function and writes the log line. operation names the Lua function, for
	// example "io.open" or "rom.path.copy_file". The first write into a project folder gives a warning. Later
	// writes into the same folder give a debug line, so a mod that writes many files does not fill the log.
	// Does nothing when dev mode found no local mods.
	void check(std::string_view operation, const std::string& target);
} // namespace h2_project_writes
