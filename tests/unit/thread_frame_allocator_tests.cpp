// The instructions that the thread frame allocator patch checks and writes.
#include "test.hpp"

#include "hades2/thread_frame_allocator.hpp"

using namespace h2test;
using namespace h2_thread_frame_allocator;

TEST("the thread frame allocator patch finds the instructions of the Mac game")
{
	// From the disassembly of ThreadBumpAllocator::ThreadBumpAllocator(unsigned long), build 143476.
	CHECK(movz_low(20, k_game_size) == 0x52840014); // mov w20, #0x2000
	CHECK(movk_high(20, k_game_size) == 0x72a00074); // movk w20, #0x3, lsl #16
	CHECK(movz_low(2, k_game_size) == 0x52840002);  // mov w2, #0x2000
	CHECK(movk_high(2, k_game_size) == 0x72a00062);  // movk w2, #0x3, lsl #16
}

TEST("the thread frame allocator patch loads 20 MB")
{
	CHECK(k_game_size == 200 * 1024);
	CHECK(k_size == 20 * 1024 * 1024);
	CHECK(movz_low(20, k_size) == 0x52800014);  // mov w20, #0x0
	CHECK(movk_high(20, k_size) == 0x72a02814); // movk w20, #0x140, lsl #16
	CHECK(movz_low(2, k_size) == 0x52800002);
	CHECK(movk_high(2, k_size) == 0x72a02802);
	// A movz and a movk load all 32 bits, so the result is exactly k_size.
	CHECK(((k_size & 0xffffu) | (k_size >> 16) << 16) == k_size);
}

TEST("the thread frame allocator patch changes the memory size before the capacity")
{
	CHECK(sizeof(k_size_loads) / sizeof(k_size_loads[0]) == 2);
	CHECK(k_size_loads[0].rd == 2 && k_size_loads[0].offset == 0x40);  // posix_memalign size
	CHECK(k_size_loads[1].rd == 20 && k_size_loads[1].offset == 0x14); // capacity, stored at +0x18
	// The pairs and the checked instructions do not overlap.
	for (const auto& load : k_size_loads)
	{
		for (const auto& expected : k_expected_instructions)
		{
			CHECK(expected.offset < load.offset || expected.offset >= load.offset + 8);
		}
	}
}
