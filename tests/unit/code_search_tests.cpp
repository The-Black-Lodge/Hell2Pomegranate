// Tests for the instruction search of the draw-time mesh skip (#103).
#include "test.hpp"

#include "hell2pomegranate/code_search.hpp"

#include <vector>

using namespace h2test;
using namespace h2_code_search;

TEST("the instruction search finds one sequence and its probe site (#103)")
{
	// ldrb w9, [x22, #0x4c]; cbz w9, <any>; cmp w9, #0x2 (the main pass check in build 1.143476)
	const std::vector<std::uint32_t> code = {0xD503201F, 0x394132C9, 0x34000129, 0x7100093F, 0xD503201F};
	const auto found = find_unique(code.data(), code.size(), {{0x394132C9}, {0x34000009, 0xFF00001F}, {0x7100093F}}, 1);
	CHECK(found.matches == 1);
	CHECK(found.site == &code[2]);

	// Another branch offset still matches, because the mask ignores it.
	const std::vector<std::uint32_t> other = {0x394132C9, 0x34FFFE89, 0x7100093F};
	CHECK(find_unique(other.data(), other.size(), {{0x394132C9}, {0x34000009, 0xFF00001F}, {0x7100093F}}, 1).site == &other[1]);
}

TEST("the instruction search gives no site for 0 or 2 matches (#103)")
{
	const std::vector<std::uint32_t> twice = {0x3941310B, 0x35FFFE8B, 0xD503201F, 0x3941310B, 0x3500008B};
	const auto found = find_unique(twice.data(), twice.size(), {{0x3941310B}, {0x3500000B, 0xFF00001F}}, 1);
	CHECK(found.matches == 2);
	CHECK(found.site == nullptr);

	const std::vector<std::uint32_t> none = {0xD503201F, 0xD503201F};
	CHECK(find_unique(none.data(), none.size(), {{0x3941310B}}, 0).matches == 0);
	CHECK(find_unique(none.data(), none.size(), {{0x3941310B}}, 0).site == nullptr);

	// Bad arguments never read out of range.
	CHECK(find_unique(nullptr, 4, {{0x1}}, 0).site == nullptr);
	CHECK(find_unique(none.data(), none.size(), {{0x1}}, 1).site == nullptr); // site_index out of the sequence
	CHECK(find_unique(none.data(), 1, {{0xD503201F}, {0xD503201F}}, 0).matches == 0); // code shorter than the sequence
}
