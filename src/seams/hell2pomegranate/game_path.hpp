// Hell2Pomegranate: copies a path into one of the game's fixed-size path buffers, only if all of it fits.
#pragma once

#include <cstddef>
#include <cstring>
#include <string>

// The size of the output buffer for fsAppendPathComponent (FS_MAX_PATH in The Forge), including the final zero.
inline constexpr std::size_t k_game_path_size = 512;

// Returns false without changing the buffer if the path is too long. It's never cut short, because that could be the
// path of a different file.
inline bool h2_copy_game_path(char* output, const std::string& path)
{
	if (path.size() >= k_game_path_size)
	{
		return false;
	}
	std::memcpy(output, path.c_str(), path.size() + 1);
	return true;
}
