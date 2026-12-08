// Hell2Pomegranate: borrowed from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE), lines
// 68-76, 179-197, 494-581 and 622-700. See text_buffers.hpp. Divergences are marked "Hell2Pomegranate:".
#include "hades2/text_buffers.hpp"

#include "logger/logger.hpp"

#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

#include <cstring>
#include <sys/mman.h>

using namespace h2_text_buffers;

namespace
{
	state g_state{};
	bool g_reported_full      = false;
	bool g_reported_game_size = false;
	// The largest temp length since ReadTextData started. ReadTextData resets the temp length while it loads.
	size_t g_temp_peak = 0;

	char* finish(result r, char* out, const char* function, size_t length)
	{
		switch (r)
		{
		case result::copied:
			if (*g_state.using_temp && *g_state.temp_length > g_temp_peak)
			{
				g_temp_peak = *g_state.temp_length;
			}
			if (!g_reported_game_size && *g_state.length > k_game_size)
			{
				g_reported_game_size = true;
				LOG(INFO) << "Text buffers: the text is larger than the 7 MB buffer of the game";
			}
			return out;
		case result::game_refused: return nullptr;
		case result::full:
			if (!g_reported_full)
			{
				g_reported_full = true;
				LOG(ERROR) << "Text buffers: " << function << " has no space for " << length << " bytes ("
				           << (*g_state.using_temp ? "temp buffer" : "buffer") << " full)";
			}
			return nullptr;
		case result::unexpected:
			LOG(ERROR) << "Text buffers: " << function << " did not write at the start of sStringsBuffer";
			return nullptr;
		}
		return nullptr;
	}

	char* hook_copy_to_strings_buffer(const char* text, size_t length)
	{
		char* out = nullptr;
		const auto r = copy_through_game(g_state, big::g_hooking->get_original<hook_copy_to_strings_buffer>(), text, length, &out);
		return finish(r, out, "CopyToStringsBuffer", length);
	}

	char* hook_cleanup_and_copy_verbatim_string(const char* text, size_t length)
	{
		char* out = nullptr;
		const auto r =
		    copy_through_game(g_state, big::g_hooking->get_original<hook_cleanup_and_copy_verbatim_string>(), text, length, &out);
		return finish(r, out, "CleanupAndCopyVerbatimString", length);
	}

	// Hell2Pomegranate: upstream does not hook this. It loads all text (at start-up and when the language changes), so
	// after it the length of the buffer is the size of all the text.
	void hook_read_text_data()
	{
		g_temp_peak = 0;
		big::g_hooking->get_original<hook_read_text_data>()();
		LOG(INFO) << usage_text(*g_state.length, g_temp_peak);
	}

	// Hell2Pomegranate: the hooks depend on how the game functions use the buffer. Before the hooks are installed, run
	// each game function on sample text, as copy_through_game does, and check where and what it writes. The game has
	// loaded no text yet, so this changes nothing that the game uses. The lengths are restored after each call.
	bool game_function_writes(copy_t game_copy, const char* text, const char* expected)
	{
		const size_t saved_length = *g_state.length;
		const bool saved_temp     = *g_state.using_temp;
		*g_state.using_temp       = false;
		*g_state.length           = 0;
		const char* made          = game_copy(text, std::strlen(text));
		const size_t written      = *g_state.length;
		*g_state.length           = saved_length;
		*g_state.using_temp       = saved_temp;
		const size_t expected_written = std::strlen(expected) + 1;
		return made == g_state.game_buffer && written == expected_written && std::memcmp(made, expected, expected_written) == 0;
	}

	char* allocate(size_t size)
	{
		// Pages that the game does not write use no memory.
		void* memory = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
		return memory == MAP_FAILED ? nullptr : static_cast<char*>(memory);
	}
} // namespace

// Upstream extend_sgg_sStringsBuffer_and_sTempStringsBuffer_max_size and the lea patches (main.cpp:622-700, 494-581).
void h2_init_text_buffers()
{
	auto& map             = big::hades2_symbol_to_address;
	const auto copy       = map.find_mangled("_ZN3sggL19CopyToStringsBufferEPKcm");
	const auto cleanup    = map.find_mangled("_ZN3sggL28CleanupAndCopyVerbatimStringEPKcm");
	const auto using_temp = map.find_mangled("_ZN3sgg16sUsingTempBufferE");
	const auto length     = map.find_mangled("_ZN3sggL17sStringsBufferLenE");
	const auto temp_len   = map.find_mangled("_ZN3sggL21sTempStringsBufferLenE");
	const auto buffer     = map.find_mangled("_ZN3sggL14sStringsBufferE");
	const auto read_text  = map.find_mangled("_ZN3sgg15GameDataManager12ReadTextDataEv");
	if (!(copy && cleanup && using_temp && length && temp_len && buffer))
	{
		LOG(WARNING) << "Text buffers stay at 7 MB: a game symbol is missing";
		return;
	}

	g_state.using_temp  = using_temp.as<bool*>();
	g_state.length      = length.as<size_t*>();
	g_state.temp_length = temp_len.as<size_t*>();
	g_state.game_buffer = buffer.as<char*>();

	// A newline becomes " \n " (backslash and n). Spaces, tabs, newlines and "\n" are removed at the two ends.
	const auto copy_function    = copy.as_func<char*(const char*, size_t)>();
	const auto cleanup_function = cleanup.as_func<char*(const char*, size_t)>();
	if (!game_function_writes(copy_function, "text", "text")
	    || !game_function_writes(cleanup_function, " a\nb\t ", "a \\n b")
	    || !game_function_writes(cleanup_function, "\nx\n", "x"))
	{
		LOG(WARNING) << "Text buffers stay at 7 MB: the text functions of the game are different";
		return;
	}

	g_state.buffer      = allocate(k_size);
	g_state.size        = k_size;
	g_state.temp_buffer = allocate(k_temp_size);
	g_state.temp_size   = k_temp_size;
	if (!g_state.buffer || !g_state.temp_buffer)
	{
		LOG(WARNING) << "Text buffers stay at 7 MB: no memory";
		return;
	}

	// Hell2Pomegranate: if only one hook is installed, the other game function uses the lengths of the larger buffers.
	// For sStringsBuffer, the game refuses text past 7 MB, so text is lost. For temp text, the game can write past
	// sTempStringsBuffer, but the temp length stays below 2 MB, and sStringsBuffer (now unused) is next in memory.
	using helper = big::hooking::detour_hook_helper;
	helper::add_now<hook_cleanup_and_copy_verbatim_string>("sgg::CleanupAndCopyVerbatimString", cleanup);
	helper::add_now<hook_copy_to_strings_buffer>("sgg::CopyToStringsBuffer", copy);
	if (!helper::original<hook_cleanup_and_copy_verbatim_string>() || !helper::original<hook_copy_to_strings_buffer>())
	{
		LOG(ERROR) << "Text buffers: a hook failed, so some text can be lost";
		return;
	}
	LOG(INFO) << "Text buffers: 7 MB -> 56 MB, temp 256 KB -> 2 MB";
	// Only for the log line, so the text buffers work without it.
	if (read_text)
	{
		helper::add_now<hook_read_text_data>("sgg::GameDataManager::ReadTextData", read_text);
	}
}
