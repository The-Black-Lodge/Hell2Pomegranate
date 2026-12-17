// The instructions that the UpdateSortScore stack patch checks and writes (#86).
#include "test.hpp"

#include "hell2pomegranate/sort_score_stack.hpp"

using namespace h2test;
using namespace h2_sort_score_stack;

namespace
{
	// The start of sgg::Obstacle::UpdateSortScore() in build 143476, from +0x0 to +0x60, and the other checked
	// instructions. The other words are not used by the patch, so they are 0.
	struct game_code
	{
		std::uint32_t words[k_words_read] = {};

		game_code()
		{
			const std::uint32_t start[] = {
			    0xa9ba6ffc, 0xa90167fa, 0xa9025ff8, 0xa90357f6, 0xa9044ff4, 0xa9057bfd, 0x910143fd, 0xd10cc3ff,
			    0xf0001268, 0xf9412508, 0xf9400108, 0xf81983a8, 0xb9478808, 0x350000a8, 0xaa0003f3, 0x940217b5,
			    0xb9478a68, 0x340001e8, 0xf85983a8, 0xf0001269, 0xf9412529, 0xf9400129, 0xeb08013f, 0x54001561,
			    0x910cc3ff,
			};
			for (std::size_t i = 0; i < sizeof start / sizeof start[0]; ++i)
			{
				words[i] = start[i];
			}
			words[0x128 / 4] = 0x910863f9;
			words[0x2fc / 4] = 0xb8385b2b;
		}
	};
} // namespace

TEST("the sort score stack patch encodes the frame instructions of the Mac game")
{
	CHECK(sub_sp(k_game_frame) == 0xd10cc3ff); // sub sp, sp, #0x330
	CHECK(add_sp(k_game_frame) == 0x910cc3ff); // add sp, sp, #0x330
	CHECK(sub_sp(k_frame) == 0xd13fc3ff);      // sub sp, sp, #0xff0
	CHECK(add_sp(k_frame) == 0x913fc3ff);      // add sp, sp, #0xff0
}

TEST("the sort score stack frame fits one instruction and keeps the stack aligned")
{
	CHECK(k_frame <= 0xfff);
	CHECK(k_frame % 16 == 0);
	CHECK(k_frame > k_game_frame);
}

TEST("the sort score work stack has space for 880 items, not 64")
{
	CHECK(work_stack_capacity(k_game_frame) == 64);
	CHECK(work_stack_capacity(k_frame) == 880);
}

TEST("the sort score stack patch reads every checked instruction")
{
	CHECK(k_prologue_offset / 4 < k_words_read);
	CHECK(k_epilogue_offset / 4 < k_words_read);
	for (const auto& expected : k_expected_instructions)
	{
		CHECK(expected.offset % 4 == 0);
		CHECK(expected.offset / 4 < k_words_read);
	}
}

TEST("the sort score stack patch accepts the game code")
{
	game_code code;
	const char* failed = "not set";
	CHECK(check(code.words, &failed) == status::ok);
	CHECK(failed == nullptr);
}

TEST("the sort score stack patch changes only the two frame sizes")
{
	game_code code;
	std::uint32_t range[k_range_words];
	make_patched_range(code.words, range);
	CHECK(k_range_words == 18);
	CHECK(range[0] == sub_sp(k_frame));
	CHECK(range[k_range_words - 1] == add_sp(k_frame));
	for (std::size_t i = 1; i + 1 < k_range_words; ++i)
	{
		CHECK(range[i] == code.words[k_prologue_offset / 4 + i]);
	}
}

TEST("the sort score stack patch finds code that it already changed")
{
	game_code code;
	std::uint32_t range[k_range_words];
	make_patched_range(code.words, range);
	for (std::size_t i = 0; i < k_range_words; ++i)
	{
		code.words[k_prologue_offset / 4 + i] = range[i];
	}
	CHECK(check(code.words) == status::already_patched);
}

TEST("the sort score stack patch stops when a checked instruction is different")
{
	for (const auto& expected : k_expected_instructions)
	{
		game_code code;
		code.words[expected.offset / 4] ^= 1;
		const char* failed = nullptr;
		CHECK(check(code.words, &failed) == status::unexpected);
		CHECK(failed == expected.text);
	}
}

TEST("the sort score stack patch stops when only one frame size is changed")
{
	{
		game_code code;
		code.words[k_prologue_offset / 4] = sub_sp(k_frame);
		CHECK(check(code.words) == status::unexpected);
	}
	{
		game_code code;
		code.words[k_epilogue_offset / 4] = add_sp(k_frame);
		CHECK(check(code.words) == status::unexpected);
	}
	{
		game_code code;
		code.words[k_prologue_offset / 4] = sub_sp(0x340);
		CHECK(check(code.words) == status::unexpected);
	}
}
