// The larger stack frame for sgg::Obstacle::UpdateSortScore (#86). See sort_score_stack.cpp.
//
// This header has the parts that the tests can use without the game. The code is from the Mac game (build 143476),
// read from its disassembly. styx (tuchandra/styx, enginepatch/crash_fixes.c, install_sort_score_fix) found the
// crash first and uses the same frame size. Hell2Modding has no such fix.
#pragma once

#include <cstddef>
#include <cstdint>

namespace h2_sort_score_stack
{
	// sgg::Obstacle::UpdateSortScore(), by its mangled name.
	inline constexpr char k_function[] = "_ZN3sgg8Obstacle15UpdateSortScoreEv";

	// The size of the local frame: "sub sp, sp, #size" in the prologue and "add sp, sp, #size" in the epilogue.
	inline constexpr std::uint32_t k_game_frame = 0x330; // 816 bytes
	inline constexpr std::uint32_t k_frame      = 0xff0; // 4080 bytes, as styx. The largest 12-bit immediate with 16-byte alignment.

	// The function keeps a stack of the attached obstacles that it must visit. The stack starts at sp + 0x218 and has
	// no bounds check. The stack canary is at x29 - 0x68, which is sp + size - 0x18. When the stack has more items
	// than the space between them, the push writes over the canary and the game stops in __stack_chk_fail.
	inline constexpr std::uint32_t k_work_stack_offset = 0x218;
	inline constexpr std::uint32_t k_canary_gap        = 0x18;

	inline constexpr std::uint32_t work_stack_capacity(std::uint32_t frame)
	{
		return (frame - k_canary_gap - k_work_stack_offset) / 4;
	}

	// arm64 "sub sp, sp, #imm" and "add sp, sp, #imm" (64-bit, no shift).
	inline constexpr std::uint32_t sub_sp(std::uint32_t imm)
	{
		return 0xd10003ffu | (imm & 0xfffu) << 10;
	}

	inline constexpr std::uint32_t add_sp(std::uint32_t imm)
	{
		return 0x910003ffu | (imm & 0xfffu) << 10;
	}

	// Offsets from the start of the function.
	inline constexpr std::size_t k_prologue_offset = 0x1c; // sub sp, sp, #0x330
	inline constexpr std::size_t k_epilogue_offset = 0x60; // add sp, sp, #0x330, the only return path

	// Other instructions that show that the frame is used as described above.
	struct expected_instruction
	{
		std::size_t offset;
		std::uint32_t instruction;
		const char* text;
	};

	inline constexpr expected_instruction k_expected_instructions[] = {
	    {0x18, 0x910143fd, "add x29, sp, #0x50"},
	    {0x2c, 0xf81983a8, "stur x8, [x29, #-0x68]"},
	    {0x128, 0x910863f9, "add x25, sp, #0x218"},
	    {0x2fc, 0xb8385b2b, "str w11, [x25, w24, uxtw #2]"},
	};

	// The number of instruction words that check() reads from the start of the function.
	inline constexpr std::size_t k_words_read = 0x300 / 4;

	enum class status
	{
		ok,              // the game frame is there; patch it
		already_patched, // the frame is already k_frame
		unexpected,      // an instruction is different; the game changed
	};

	// code points to the first k_words_read instruction words of the function. If the result is not ok, the
	// failed_text is the instruction that is different, when it is known.
	inline status check(const std::uint32_t* code, const char** failed_text = nullptr)
	{
		const char* failed = nullptr;
		status result      = status::ok;
		for (const auto& expected : k_expected_instructions)
		{
			if (code[expected.offset / 4] != expected.instruction)
			{
				failed = expected.text;
				result = status::unexpected;
				break;
			}
		}
		if (result == status::ok)
		{
			const std::uint32_t prologue = code[k_prologue_offset / 4];
			const std::uint32_t epilogue = code[k_epilogue_offset / 4];
			if (prologue == sub_sp(k_frame) && epilogue == add_sp(k_frame))
			{
				result = status::already_patched;
			}
			else if (prologue != sub_sp(k_game_frame))
			{
				failed = "sub sp, sp, #0x330";
				result = status::unexpected;
			}
			else if (epilogue != add_sp(k_game_frame))
			{
				failed = "add sp, sp, #0x330";
				result = status::unexpected;
			}
		}
		if (failed_text)
		{
			*failed_text = failed;
		}
		return result;
	}

	// The patch writes one range, from the prologue instruction to the epilogue instruction, so that the two
	// changes are made together or not at all.
	inline constexpr std::size_t k_range_words = (k_epilogue_offset - k_prologue_offset) / 4 + 1;

	// Copies the range from code and changes the two frame sizes in the copy.
	inline void make_patched_range(const std::uint32_t* code, std::uint32_t (&out)[k_range_words])
	{
		for (std::size_t i = 0; i < k_range_words; ++i)
		{
			out[i] = code[k_prologue_offset / 4 + i];
		}
		out[0]                 = sub_sp(k_frame);
		out[k_range_words - 1] = add_sp(k_frame);
	}
} // namespace h2_sort_score_stack

// Hell2Pomegranate: called once at start, after the symbols are known.
void h2_patch_sort_score_stack();
