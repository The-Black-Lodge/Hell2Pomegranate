// Tests for the thread table and the summary of the Lua thread check (#101).
#include "test.hpp"

#include "hell2pomegranate/lua_thread_check.hpp"

#include <thread>

using namespace h2test;
using namespace h2_lua_thread_check;

TEST("the Lua thread table records each thread once for each function (#101)")
{
	thread_table table;
	CHECK(table.record(lua_execute, 1, true));
	CHECK(!table.record(lua_execute, 1, true));
	CHECK(table.record(lua_alloc, 1, true)); // another function is a new entry
	CHECK(!table.record(lua_alloc, 1, true, 4096));
	CHECK(!table.any_other_thread());

	const auto entries = table.entries();
	CHECK(entries.size() == 2);
	CHECK(entries[0].calls == 2);
	CHECK(entries[1].calls == 4097);

	CHECK(table.record(lua_alloc, 7, false));
	CHECK(table.any_other_thread());
}

TEST("the Lua thread table is safe on many threads (#101)")
{
	thread_table table;
	std::vector<std::thread> threads;
	for (std::uint64_t id = 1; id <= 4; ++id)
	{
		threads.emplace_back(
		    [&table, id]
		    {
			    for (int i = 0; i < 1000; ++i)
			    {
				    table.record(lua_alloc, id, false);
			    }
		    });
	}
	for (auto& thread : threads)
	{
		thread.join();
	}
	const auto entries = table.entries();
	CHECK(entries.size() == 4);
	for (const auto& entry : entries)
	{
		CHECK(entry.calls == 1000);
	}
}

TEST("the Lua thread check summary (#101)")
{
	thread_table main_only;
	main_only.record(lua_execute, 5, true, 10);
	auto lines = summary_lines(main_only.entries());
	CHECK(lines.size() == 2);
	CHECK(lines[0] == "Lua thread check: luaV_execute on thread 5 (main): 10 calls");
	CHECK(lines[1] == "Lua thread check: result: Lua was called from the main thread only.");

	thread_table two;
	two.record(lua_execute, 5, true);
	two.record(lua_alloc, 9, false, 3);
	lines = summary_lines(two.entries());
	CHECK(lines.size() == 3);
	CHECK(lines[1] == "Lua thread check: l_malloc on thread 9 (not main): 3 calls");
	CHECK(lines[2] == "Lua thread check: result: Lua was called from more than one thread.");

	CHECK(summary_lines({}).back() == "Lua thread check: result: Lua was called from the main thread only.");
}
