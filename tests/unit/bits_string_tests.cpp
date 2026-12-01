// Bits and string helper behaviour. No game.
#include "test.hpp"

#include "bits/bits.hpp"
#include "string/string.hpp"

using namespace h2test;

TEST("bit helpers set clear and test flags")
{
	int flags = 0;
	big::bits::set_bit(&flags, 1);
	CHECK(flags == 2);
	CHECK(big::bits::has_bit_set(&flags, 1));
	CHECK(!big::bits::has_bit_set(&flags, 0));
	big::bits::set_bits(&flags, 0b1100);
	CHECK(flags == 0b1110);
	CHECK(big::bits::has_bits_set(&flags, 0b0110));
	CHECK(!big::bits::has_bits_set(&flags, 0b0001));
	big::bits::clear_bit(&flags, 1);
	CHECK(flags == 0b1100);
	big::bits::clear_bits(&flags, 0b0100);
	CHECK(flags == 0b1000);
}

TEST("string helpers split trim case and replace")
{
	CHECK(big::string::starts_with("pre", "prefix"));
	CHECK(!big::string::starts_with("fix", "prefix"));

	const auto parts = big::string::split("a=b=c", '=', 2);
	CHECK(parts.size() == 2);
	CHECK(parts[0] == "a");
	CHECK(parts[1] == "b=c");

	const auto words = big::string::split("one--two--three", "--");
	CHECK(words.size() == 3);
	CHECK(words[0] == "one" && words[1] == "two" && words[2] == "three");

	CHECK(big::string::replace("a\\b\\c", "\\", "/") == "a/b/c");
	CHECK(big::string::to_lower("AbC") == "abc");
	CHECK(big::string::to_upper("AbC") == "ABC");

	std::string spaced = "  hi  ";
	big::string::trim(spaced);
	CHECK(spaced == "hi");

	CHECK(big::string::get_text_value<int>("42") == 42);
	CHECK(big::string::get_text_value<int>("not-a-number") == 0);
	CHECK(big::string::get_text_value<std::string>("keep") == "keep");
}
