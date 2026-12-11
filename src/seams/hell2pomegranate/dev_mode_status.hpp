// Hell2Pomegranate: the dev mode hot reload status (#111 "Dev mode overlay"). The local mod watcher thread records
// what happened (the last queued reload, the watch problems, one for each mod) and the game thread records the last lovely patch
// table rebuild; the DEV MODE menu reads a mutex-kept snapshot. It follows the lovely_rebuild pattern: the watcher
// thread never touches game state, it only records here. The time text is one pure function, so the tests can check
// the format without the game.
#pragma once

#include <ctime>
#include <map>
#include <string>

namespace h2_dev_mode_status
{
	// One readable copy of the status. The menu draws from a snapshot, never from the live state.
	struct status
	{
		std::string last_reload_guid; // the mod that was queued for reload last; empty when none happened
		std::tm      last_reload_time{}; // the local time of that reload; only meaningful when has_reload is true
		bool         has_reload = false;

		std::tm last_rebuild_time{};   // the local time of the last lovely patch table rebuild
		bool    has_rebuild = false;   // false until the first rebuild after the game start

		std::map<std::string, std::string> problems; // guid -> watch problem; no entry when the mod has no problem
	};

	// The watcher thread: records that guid was queued for a reload. Safe to call any time, from any thread.
	void record_reload(const std::string& guid);

	// The game thread: records that the lovely patch table was rebuilt. Safe to call any time, from any thread.
	void record_rebuild();

	// The watcher thread: records the watch problem of one mod. An empty problem erases the entry for that guid
	// (its folders can be read again). The problem of one mod never changes the problem of another mod.
	// Safe to call any time, from any thread.
	void record_problem(const std::string& guid, const std::string& problem);

	// Any thread: a copy of the status under the mutex.
	status take_snapshot();

	// Test only: clears the status, so a test does not depend on another test's records.
	void reset();

	// Pure: the "HH:MM:SS" local time text for the menu. The caller checks has_reload/has_rebuild first.
	std::string time_text(const std::tm& time);
} // namespace h2_dev_mode_status
