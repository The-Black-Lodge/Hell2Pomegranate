// Hell2Pomegranate: borrowed from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE), lines
// 3084-3106. See thread_frame_allocator.hpp. Divergences are marked "Hell2Pomegranate:".
#include "hades2/thread_frame_allocator.hpp"

#include "logger/logger.hpp"

#include <hades2/pdb_symbol_map.hpp>

#include <cstring>

extern "C"
{
#include "frida-gum.h"
}

using namespace h2_thread_frame_allocator;

namespace
{
	std::uint32_t read_instruction(const std::uint8_t* code, size_t offset)
	{
		std::uint32_t instruction = 0;
		std::memcpy(&instruction, code + offset, sizeof instruction);
		return instruction;
	}

	// Hell2Pomegranate: upstream writes each patch without a check. Here every instruction is checked first, and
	// nothing changes if one is different.
	bool code_is_expected(const std::uint8_t* code)
	{
		for (const auto& load : k_size_loads)
		{
			if (read_instruction(code, load.offset) != movz_low(load.rd, k_game_size)
			    || read_instruction(code, load.offset + 4) != movk_high(load.rd, k_game_size))
			{
				LOG(WARNING) << "Thread frame allocator: expected \"mov w" << load.rd << ", #0x32000\" at +0x" << std::hex
				             << load.offset << std::dec;
				return false;
			}
		}
		for (const auto& expected : k_expected_instructions)
		{
			if (read_instruction(code, expected.offset) != expected.instruction)
			{
				LOG(WARNING) << "Thread frame allocator: expected \"" << expected.text << "\" at +0x" << std::hex
				             << expected.offset << std::dec;
				return false;
			}
		}
		return true;
	}

} // namespace

// Upstream src/main.cpp:3084-3106. Hell2Pomegranate: called from the dylib constructor, before any thread makes its
// allocator.
void h2_patch_thread_frame_allocator()
{
	const auto constructor = big::hades2_symbol_to_address.find_mangled(k_constructor);
	if (!constructor)
	{
		LOG(WARNING) << "Thread frame allocator stays at 200 KB: the constructor is missing";
		return;
	}
	auto* code = constructor.as<std::uint8_t*>();
	if (!code_is_expected(code))
	{
		LOG(WARNING) << "Thread frame allocator stays at 200 KB: the code of the game is different";
		return;
	}

	// Each movz and movk pair is one write. See k_size_loads for the order.
	for (const auto& load : k_size_loads)
	{
		const std::uint32_t words[2] = {movz_low(load.rd, k_size), movk_high(load.rd, k_size)};
		gum_init_embedded();
		const bool ok = gum_memory_patch_code(code + load.offset, sizeof words,
		                                      [](gpointer mem, gpointer data) { std::memcpy(mem, data, 2 * sizeof(std::uint32_t)); },
		                                      const_cast<std::uint32_t*>(words));
		if (!ok)
		{
			LOG(ERROR) << "Thread frame allocator: could not change the code at +0x" << std::hex << load.offset
			           << std::dec << ", so the capacity stays at 200 KB";
			return;
		}
	}
	LOG(INFO) << "Thread frame allocator: 200 KB -> 20 MB";
}
