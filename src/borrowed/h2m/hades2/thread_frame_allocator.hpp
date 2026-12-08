// Hell2Pomegranate: borrowed from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE), lines
// 3084-3106: the thread frame allocator size. Each thread has a sgg::ThreadBumpAllocator of 200 KB. Mods can use more.
// Then the game logs "ThreadBumpAllocator out of memory" and the caller gets no memory. Upstream changes the size to
// 20 MB. Divergences are marked "Hell2Pomegranate:".
//
// This header has the parts that the tests can use without the game. The code is from the Mac game (build 143476),
// read from its disassembly. styx (tuchandra/styx) found the same code first.
#pragma once

#include <cstddef>
#include <cstdint>

namespace h2_thread_frame_allocator
{
	inline constexpr std::uint32_t k_game_size = 0x32000;   // 200 KB
	inline constexpr std::uint32_t k_size      = 0x1400000; // 20 MB, as upstream

	// The arm64 instructions that load a 32-bit value: movz sets the low 16 bits, movk the high 16 bits.
	inline constexpr std::uint32_t movz_low(std::uint32_t rd, std::uint32_t value)
	{
		return 0x52800000u | (value & 0xffffu) << 5 | rd;
	}

	inline constexpr std::uint32_t movk_high(std::uint32_t rd, std::uint32_t value)
	{
		return 0x72a00000u | (value >> 16 & 0xffffu) << 5 | rd;
	}

	// Hell2Pomegranate: upstream changes two x86 constants in sgg::App::GetThreadFrameAllocator. On the Mac, the
	// constructor sgg::ThreadBumpAllocator::ThreadBumpAllocator(unsigned long) does not use its size argument. It loads
	// 200 KB two times, in w20 for the capacity (+0x18) and in w2 for posix_memalign. Each load is a movz and a movk.
	struct size_load
	{
		size_t offset; // of the movz; the movk is next
		std::uint32_t rd;
	};

	inline constexpr char k_constructor[] = "_ZN3sgg19ThreadBumpAllocatorC1Em";
	// The memory size first, then the capacity. If the second change fails, the capacity stays smaller than the
	// memory, which is safe.
	inline constexpr size_load k_size_loads[] = {{0x40, 2}, {0x14, 20}};

	// Other instructions of the constructor that show that the loads are used as described above.
	struct expected_instruction
	{
		size_t offset;
		std::uint32_t instruction;
		const char* text;
	};

	inline constexpr expected_instruction k_expected_instructions[] = {
	    {0x48, 0x94049346, "bl posix_memalign"},
	    {0x60, 0xf9000c14, "str x20, [x0, #0x18]"},
	};
} // namespace h2_thread_frame_allocator
