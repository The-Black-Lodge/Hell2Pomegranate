// The larger text buffers: the game function writes at the start of its buffer, and the hook copies the text.
#include "test.hpp"

#include "hades2/text_buffers.hpp"

#include <cstring>
#include <string>
#include <vector>

using namespace h2test;
using namespace h2_text_buffers;

namespace
{
	bool g_using_temp     = false;
	size_t g_length       = 0;
	size_t g_temp_length  = 0;
	std::vector<char> g_game_buffer(4096);
	bool g_seen_temp      = true;
	size_t g_seen_length  = 1;

	// Like sgg::CopyToStringsBuffer: write the text and a 0 at sStringsBuffer + sStringsBufferLen.
	char* fake_copy(const char* text, size_t length)
	{
		g_seen_temp   = g_using_temp;
		g_seen_length = g_length;
		if (g_length + length + 1 > g_game_buffer.size())
		{
			return nullptr;
		}
		char* out = g_game_buffer.data() + g_length;
		std::memcpy(out, text, length);
		out[length] = 0;
		g_length += length + 1;
		return out;
	}

	char* fake_refuse(const char*, size_t)
	{
		return nullptr;
	}

	// A function that does not write at the start of the buffer.
	char* fake_wrong_place(const char* text, size_t length)
	{
		char* out = g_game_buffer.data() + 8;
		std::memcpy(out, text, length);
		out[length] = 0;
		g_length += length + 1;
		return out;
	}

	struct buffers
	{
		std::vector<char> main = std::vector<char>(64);
		std::vector<char> temp = std::vector<char>(16);

		state make()
		{
			g_using_temp  = false;
			g_length      = 0;
			g_temp_length = 0;
			return {&g_using_temp, &g_length, &g_temp_length, g_game_buffer.data(), main.data(), main.size(), temp.data(), temp.size()};
		}
	};
} // namespace

TEST("text goes to the end of the larger buffer, and the game writes at the start of its own")
{
	buffers b;
	const auto s = b.make();
	char* out    = nullptr;
	CHECK(copy_through_game(s, fake_copy, "abc", 3, &out) == result::copied);
	CHECK(out == b.main.data() && std::string(out) == "abc");
	CHECK(g_length == 4 && g_seen_length == 0 && !g_seen_temp);

	CHECK(copy_through_game(s, fake_copy, "de", 2, &out) == result::copied);
	CHECK(out == b.main.data() + 4 && std::string(out) == "de");
	CHECK(g_length == 7 && g_seen_length == 0);
	// The first text is still there.
	CHECK(std::string(b.main.data()) == "abc");
}

TEST("temp text goes to the larger temp buffer, and the game writes to its main buffer")
{
	buffers b;
	const auto s = b.make();
	char* out    = nullptr;
	g_length     = 10; // main text that is already there
	g_using_temp = true;
	CHECK(copy_through_game(s, fake_copy, "tmp", 3, &out) == result::copied);
	CHECK(out == b.temp.data() && std::string(out) == "tmp");
	CHECK(g_temp_length == 4);
	// The game function saw the main buffer, empty. Then the flag and the main length came back.
	CHECK(!g_seen_temp && g_seen_length == 0);
	CHECK(g_using_temp && g_length == 10);
}

TEST("text that does not fit is refused, and the lengths do not change")
{
	buffers b;
	const auto s = b.make();
	char* out    = nullptr;
	g_using_temp = true;
	CHECK(copy_through_game(s, fake_copy, "0123456789", 10, &out) == result::copied);
	CHECK(copy_through_game(s, fake_copy, "abcde", 5, &out) == result::full);
	CHECK(out == nullptr && g_temp_length == 11 && g_length == 0);
	// Exactly full is fine: 11 + 5 = 16.
	CHECK(copy_through_game(s, fake_copy, "abcd", 4, &out) == result::copied);
	CHECK(g_temp_length == 16);
}

TEST("a refusal of the game function is passed on, and the lengths do not change")
{
	buffers b;
	const auto s = b.make();
	char* out    = nullptr;
	g_length     = 5;
	CHECK(copy_through_game(s, fake_refuse, "abc", 3, &out) == result::game_refused);
	CHECK(out == nullptr && g_length == 5 && !g_using_temp);
}

TEST("text that the game function did not write at the start of its buffer is refused")
{
	buffers b;
	const auto s = b.make();
	char* out    = nullptr;
	CHECK(copy_through_game(s, fake_wrong_place, "abc", 3, &out) == result::unexpected);
	CHECK(out == nullptr && g_length == 0);
}

TEST("the larger text buffers are 8 times the game buffers, as in Hell2Modding")
{
	CHECK(k_game_size == 0x700000 && k_game_temp_size == 0x40000);
	CHECK(k_size == 56 * 1024 * 1024 && k_temp_size == 2 * 1024 * 1024);
}

TEST("the text buffer log line gives the size of the text")
{
	CHECK(usage_text(3'690'000, 12 * 1024)
	      == "Text buffers: 3.69 MB of 56 MB used (50% of the 7 MB of the game), temp text up to 12 KB of 2048 KB");
	CHECK(usage_text(k_game_size + 1, 1) == "Text buffers: 7.34 MB of 56 MB used (100% of the 7 MB of the game), temp text up to 1 KB of 2048 KB");
	CHECK(usage_text(0, 0) == "Text buffers: 0.00 MB of 56 MB used (0% of the 7 MB of the game), temp text up to 0 KB of 2048 KB");
}
