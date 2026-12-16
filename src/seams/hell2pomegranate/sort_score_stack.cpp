// Hell2Pomegranate: no upstream counterpart. Hell2Modding does not change sgg::Obstacle::UpdateSortScore. styx
// (tuchandra/styx, enginepatch/crash_fixes.c, install_sort_score_fix) makes the same change. This code was written
// from the disassembly of the Mac game and does not use styx code.
//
// The function visits the obstacles attached to an obstacle, and their attached obstacles, with a work stack in its
// stack frame. The game frame has space for 64 items. With more (for example at the start of Asphodel in Zagreus
// Journey), the game stops with "stack buffer overflow" (#86). The patch makes the frame 4080 bytes, so the work
// stack has space for 880 items. The other locals keep their offsets from sp, and the canary keeps its offset from
// x29. See sort_score_stack.hpp.
//
// The patch runs at start, before the game draws a frame, so no thread is in the function.
#include "sort_score_stack.hpp"

#include "logger/logger.hpp"

#include <hades2/pdb_symbol_map.hpp>

#include <cstring>

extern "C"
{
#include "frida-gum.h"
}

using namespace h2_sort_score_stack;

void h2_patch_sort_score_stack()
{
	const auto function = big::hades2_symbol_to_address.find_mangled(k_function);
	if (!function)
	{
		LOG(ERROR) << "Sort score stack: sgg::Obstacle::UpdateSortScore is missing; many attached obstacles can crash the game";
		return;
	}

	auto* code = function.as<std::uint32_t*>();
	std::uint32_t words[k_words_read];
	std::memcpy(words, code, sizeof words);

	const char* failed = nullptr;
	switch (check(words, &failed))
	{
	case status::already_patched:
		LOG(INFO) << "Sort score stack: already " << k_frame << " bytes";
		return;
	case status::unexpected:
		LOG(ERROR) << "Sort score stack: expected \"" << (failed ? failed : "?")
		           << "\" in sgg::Obstacle::UpdateSortScore (game updated?); the frame stays at " << k_game_frame << " bytes";
		return;
	case status::ok:
		break;
	}

	std::uint32_t range[k_range_words];
	make_patched_range(words, range);
	gum_init_embedded();
	const bool ok = gum_memory_patch_code(code + k_prologue_offset / 4,
	                                      sizeof range,
	                                      [](gpointer mem, gpointer data) { std::memcpy(mem, data, sizeof(std::uint32_t) * k_range_words); },
	                                      range);
	if (!ok)
	{
		LOG(ERROR) << "Sort score stack: could not change the code; the frame stays at " << k_game_frame << " bytes";
		return;
	}
	LOG(INFO) << "Sort score stack: " << k_game_frame << " -> " << k_frame << " bytes (" << work_stack_capacity(k_game_frame)
	          << " -> " << work_stack_capacity(k_frame) << " attached obstacles)";
}
