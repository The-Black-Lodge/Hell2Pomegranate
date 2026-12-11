// Hell2Pomegranate: the Lua thread check (#101). A temporary diagnostic. It answers one question: does the Mac game
// call Lua from more than one thread? Hell2Modding locks l_malloc for a Lua VM corruption on Windows (commit
// 9826cf2, "tentative"). The Mac adds that lock only if Lua runs on more than one thread.
//
// The check is off by default. It turns on when the file `lua-thread-check` is in the Hell2Pomegranate folder
// (~/Library/Application Support/Hell2Pomegranate). Then it hooks luaV_execute and l_malloc. The log gets one line
// the first time each thread calls each function, with a short backtrace for a thread that is not the main thread,
// and a count summary when the game exits. Each thread adds its calls in steps of 4096, so the counts are low by
// up to 4095 for each thread. Remove this code when #101 is decided.
#pragma once

#include <cstdint>
#include <format>
#include <mutex>
#include <string>
#include <vector>

namespace h2_lua_thread_check
{
	// The name of the file that turns the check on.
	inline constexpr const char* k_marker_name = "lua-thread-check";

	enum function : int
	{
		lua_execute = 0, // luaV_execute: Lua code runs
		lua_alloc   = 1, // l_malloc: the game's Lua allocator
		function_count,
	};

	inline const char* function_name(function which);

	// The threads seen for each function, with their call counts. Thread-safe.
	class thread_table
	{
	public:
		struct entry
		{
			function which;
			std::uint64_t thread_id;
			bool is_main;
			std::uint64_t calls;
		};

		// Adds calls. Returns true for the first record of this function on this thread.
		bool record(function which, std::uint64_t thread_id, bool is_main, std::uint64_t calls = 1);

		std::vector<entry> entries() const;

		// True if a function was called on a thread that is not the main thread.
		bool any_other_thread() const;

	private:
		mutable std::mutex m_mutex;
		std::vector<entry> m_entries;
	};

	// The summary lines for the log. Pure.
	inline std::vector<std::string> summary_lines(const std::vector<thread_table::entry>& entries);

	// Installs the hooks if the marker file is in base_dir. Call it at boot, before the hooks are enabled.
	void init(const std::string& base_dir);

	// Writes the summary to the log. Does nothing when the check is off. Call it when the game exits.
	void report();

	inline const char* function_name(function which)
	{
		switch (which)
		{
		case lua_execute:
			return "luaV_execute";
		case lua_alloc:
			return "l_malloc";
		default:
			return "?";
		}
	}

	inline bool thread_table::record(function which, std::uint64_t thread_id, bool is_main, std::uint64_t calls)
	{
		std::lock_guard lock(m_mutex);
		for (auto& entry : m_entries)
		{
			if (entry.which == which && entry.thread_id == thread_id)
			{
				entry.calls += calls;
				return false;
			}
		}
		m_entries.push_back({which, thread_id, is_main, calls});
		return true;
	}

	inline std::vector<thread_table::entry> thread_table::entries() const
	{
		std::lock_guard lock(m_mutex);
		return m_entries;
	}

	inline bool thread_table::any_other_thread() const
	{
		std::lock_guard lock(m_mutex);
		for (const auto& entry : m_entries)
		{
			if (!entry.is_main)
			{
				return true;
			}
		}
		return false;
	}

	inline std::vector<std::string> summary_lines(const std::vector<thread_table::entry>& entries)
	{
		std::vector<std::string> lines;
		bool other = false;
		for (const auto& entry : entries)
		{
			other = other || !entry.is_main;
			lines.push_back(std::format("Lua thread check: {} on thread {} ({}): {} calls",
			                            function_name(entry.which),
			                            entry.thread_id,
			                            entry.is_main ? "main" : "not main",
			                            entry.calls));
		}
		lines.push_back(other ? "Lua thread check: result: Lua was called from more than one thread."
		                      : "Lua thread check: result: Lua was called from the main thread only.");
		return lines;
	}
} // namespace h2_lua_thread_check
