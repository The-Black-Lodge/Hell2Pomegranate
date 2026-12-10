// The dev mode hot reload status (#111 "Dev mode overlay"), from dev_mode_status.cpp. The watcher thread records
// reloads and watch problems; the game thread records rebuilds; the DEV MODE menu reads a snapshot. These checks
// cover the record/snapshot handoff and the time text; the menu itself is manual.
#include "test.hpp"

#include "hell2pomegranate/dev_mode_status.hpp"

#include <thread>
#include <vector>

using namespace h2test;
using namespace h2_dev_mode_status;

TEST("the status starts empty after a reset")
{
	reset();

	const auto s = take_snapshot();
	CHECK(!s.has_reload);
	CHECK(!s.has_rebuild);
	CHECK(s.last_reload_guid.empty());
	CHECK(s.problem.empty());
}

TEST("record_reload keeps the guid and marks the reload")
{
	reset();

	record_reload("AuthorName-DevMod");

	const auto s = take_snapshot();
	CHECK(s.has_reload);
	CHECK(s.last_reload_guid == "AuthorName-DevMod");
	// The rebuild flag is a separate record; recording a reload does not touch it.
	CHECK(!s.has_rebuild);

	// A second reload replaces the first guid, like the last watcher change wins.
	record_reload("AuthorName-OtherMod");
	const auto s2 = take_snapshot();
	CHECK(s2.has_reload);
	CHECK(s2.last_reload_guid == "AuthorName-OtherMod");
}

TEST("record_rebuild marks the rebuild without touching the reload")
{
	reset();

	record_rebuild();

	const auto s = take_snapshot();
	CHECK(s.has_rebuild);
	CHECK(!s.has_reload); // a rebuild does not imply a reload
	CHECK(s.last_reload_guid.empty());

	// The reload and the rebuild records do not overwrite each other.
	record_reload("AuthorName-DevMod");
	const auto s2 = take_snapshot();
	CHECK(s2.has_rebuild);
	CHECK(s2.has_reload);
	CHECK(s2.last_reload_guid == "AuthorName-DevMod");
}

TEST("record_problem sets the problem and an empty problem clears it")
{
	reset();

	record_problem("the folder cannot be read");
	CHECK(take_snapshot().problem == "the folder cannot be read");

	// The recovery path records an empty problem, so the menu shows no problem line.
	record_problem("");
	CHECK(take_snapshot().problem.empty());
}

TEST("the time text formats hours, minutes, and seconds with two digits")
{
	std::tm t{};
	t.tm_hour = 9;
	t.tm_min  = 5;
	t.tm_sec  = 42;
	CHECK(time_text(t) == "09:05:42");

	t.tm_hour = 23;
	t.tm_min  = 59;
	t.tm_sec  = 59;
	CHECK(time_text(t) == "23:59:59");

	// The zero tm (the default status fields) formats as 00:00:00, but the menu only shows the text when the
	// has_reload/has_rebuild flag is set.
	CHECK(time_text(std::tm{}) == "00:00:00");
}

TEST("concurrent records from the watcher and the game thread do not race")
{
	reset();

	std::vector<std::thread> threads;
	for (int i = 0; i < 4; i++)
	{
		threads.emplace_back([i]() {
			for (int n = 0; n < 1000; n++)
			{
				record_reload("AuthorName-DevMod-" + std::to_string(i));
				record_rebuild();
				record_problem("problem " + std::to_string(n));
			}
		});
	}
	for (auto& t : threads)
	{
		t.join();
	}

	// The snapshot is a copy under the mutex, so it is always one consistent record, whatever order the threads
	// used. The values must all come from this test run.
	const auto s = take_snapshot();
	CHECK(s.has_reload);
	CHECK(s.has_rebuild);
	CHECK(s.last_reload_guid.starts_with("AuthorName-DevMod-"));
	CHECK(s.problem.starts_with("problem "));
}