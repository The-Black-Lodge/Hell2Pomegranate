// The lovely patch table rebuild flag (#108 "Hot reload"), from lovely_rebuild.cpp. The watcher thread requests a
// rebuild; the game thread takes it once. PATCH_TABLE is static mut inside lovely-lib, so only the game thread may
// rebuild. These checks cover the flag handoff; the rebuild itself needs the game and is manual.
#include "test.hpp"

#include "hell2pomegranate/lovely_rebuild.hpp"

#include <thread>
#include <vector>

using namespace h2test;
using namespace h2_lovely_rebuild;

TEST("the rebuild flag hands one request to the game thread")
{
	// Clear the flag first, so this test does not depend on another test's requests.
	while (take())
	{
	}

	CHECK(!take());

	request();
	CHECK(take());
	CHECK(!take()); // the flag clears after one take

	// A new request after the take is kept for the next one.
	request();
	CHECK(take());
}

TEST("the rebuild flag merges concurrent requests into one take")
{
	while (take())
	{
	}

	std::vector<std::thread> threads;
	for (int i = 0; i < 4; i++)
	{
		threads.emplace_back([]() {
			for (int n = 0; n < 1000; n++)
			{
				request();
			}
		});
	}
	for (auto& t : threads)
	{
		t.join();
	}

	// The flag is one bit: however many requests arrive, the game thread sees it set, takes it once, and then it
	// is clear again.
	CHECK(take());
	CHECK(!take());
}
