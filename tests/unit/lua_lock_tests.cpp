// Tests for the lock on the game's Lua allocator (#101).
#include "test.hpp"

#include "hell2pomegranate/lua_lock.hpp"

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

using namespace h2test;

namespace
{
	std::atomic<int> g_inside{0};
	std::atomic<int> g_most_inside{0};
	std::atomic<int> g_calls{0};

	void* fake_alloc(void* ud, void*, std::size_t, std::size_t nsize)
	{
		const int now = ++g_inside;
		int most      = g_most_inside.load();
		while (now > most && !g_most_inside.compare_exchange_weak(most, now))
		{
		}
		if (nsize == 1)
		{
			std::this_thread::sleep_for(std::chrono::microseconds(50)); // keep the lock for a short time
		}
		++g_calls;
		--g_inside;
		return ud;
	}

	std::recursive_mutex g_mutex;

	// Calls the allocator again while it holds the lock, as Lua does when a C function runs Lua.
	void* nested_alloc(void* ud, void* ptr, std::size_t osize, std::size_t nsize)
	{
		return h2_lua_lock::locked_alloc(g_mutex, fake_alloc, ud, ptr, osize, nsize);
	}
} // namespace

TEST("the Lua allocator lock lets one thread in at a time (#101)")
{
	g_inside = 0;
	g_most_inside = 0;
	g_calls = 0;
	std::vector<std::thread> threads;
	for (int t = 0; t < 4; ++t)
	{
		threads.emplace_back(
		    []
		    {
			    for (int i = 0; i < 200; ++i)
			    {
				    h2_lua_lock::locked_alloc(g_mutex, fake_alloc, nullptr, nullptr, 0, 1);
			    }
		    });
	}
	for (auto& thread : threads)
	{
		thread.join();
	}
	CHECK(g_calls == 800);
	CHECK(g_most_inside == 1);
}

TEST("the Lua allocator lock can be taken again on the same thread (#101)")
{
	int marker = 0;
	CHECK(h2_lua_lock::locked_alloc(g_mutex, nested_alloc, &marker, nullptr, 0, 8) == &marker);
	CHECK(g_mutex.try_lock()); // the lock is free again
	g_mutex.unlock();
}
