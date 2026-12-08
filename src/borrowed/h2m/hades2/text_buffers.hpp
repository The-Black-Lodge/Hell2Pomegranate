// Hell2Pomegranate: borrowed from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE), lines
// 68-76, 179-197, 494-581 and 622-700: the larger sStringsBuffer and sTempStringsBuffer. The game copies all text that
// it loads into sStringsBuffer (7 MB). It uses sTempStringsBuffer (256 KB) while sUsingTempBuffer is set. Mods add
// text, and some languages are longer than English. Upstream makes both buffers 8 times larger. Divergences are
// marked "Hell2Pomegranate:".
//
// Hell2Pomegranate: upstream moves each use of the buffers to new buffers and changes the size limits in the code.
// On the Mac, only CopyToStringsBuffer and CleanupAndCopyVerbatimString use the buffers, and many of their limits do
// not fit in an arm64 instruction. So the hooks let the game function write into the start of sStringsBuffer, which
// is now free, and copy the result into a larger buffer. The game code makes the text, so the text is the same.
// The offsets in the larger buffers are the length variables of the game, so GameDataManager::ReadTextData still
// resets them.
//
// This header has the parts that the tests can use without the game. The layout is from the Mac game (build 143476),
// read from its disassembly. styx (tuchandra/styx) found the same code first.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace h2_text_buffers
{
	inline constexpr size_t k_game_size      = 7'340'032; // sStringsBuffer
	inline constexpr size_t k_game_temp_size = 262'144;   // sTempStringsBuffer
	inline constexpr size_t k_size           = k_game_size * 8;
	inline constexpr size_t k_temp_size      = k_game_temp_size * 8;

	// sgg::CopyToStringsBuffer and sgg::CleanupAndCopyVerbatimString: (text, length) -> the copy, or null if it does
	// not fit. Each adds the bytes that it writes, with the 0 at the end, to the length of the buffer.
	using copy_t = char* (*)(const char* text, size_t length);

	// The variables of the game, and the larger buffers.
	struct state
	{
		bool* using_temp;
		size_t* length;      // sStringsBufferLen: the offset in `buffer`
		size_t* temp_length; // sTempStringsBufferLen: the offset in `temp_buffer`
		char* game_buffer;   // sStringsBuffer: where the game function writes
		char* buffer;
		size_t size;
		char* temp_buffer;
		size_t temp_size;
	};

	enum class result
	{
		copied,
		game_refused, // the game function returned null (it logs why)
		full,
		unexpected,   // the game function did not write at the start of game_buffer
	};

	// Calls the game function so that it writes at the start of game_buffer, then copies its output to the end of the
	// larger buffer. On success, *out is the copy in the larger buffer.
	inline result copy_through_game(const state& s, copy_t game_copy, const char* text, size_t length, char** out)
	{
		*out              = nullptr;
		const bool temp   = *s.using_temp;
		size_t* used      = temp ? s.temp_length : s.length;
		char* target      = temp ? s.temp_buffer : s.buffer;
		const size_t size = temp ? s.temp_size : s.size;
		const size_t start = *used;

		// The game function writes to sStringsBuffer + sStringsBufferLen, so make that the start of sStringsBuffer.
		// It always uses sStringsBuffer, also for temp text, because the game does not check the size of
		// sTempStringsBuffer in all cases.
		const size_t saved_length = *s.length;
		*s.using_temp             = false;
		*s.length                 = 0;
		char* made                = game_copy(text, length);
		const size_t written      = *s.length;
		*s.length                 = saved_length;
		*s.using_temp             = temp;

		if (!made)
		{
			return result::game_refused;
		}
		if (made != s.game_buffer || written == 0 || written > k_game_size)
		{
			return result::unexpected;
		}
		if (written > size || start > size - written)
		{
			return result::full;
		}
		std::memcpy(target + start, made, written);
		*used = start + written;
		*out  = target + start;
		return result::copied;
	}
} // namespace h2_text_buffers
