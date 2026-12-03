// Hell2Pomegranate platform seam for ReturnOfModdingBase src/directory_watcher/directory_watcher.hpp @ 693360501a.
// Same interface. Upstream uses ReadDirectoryChangesW on one directory (no subtree) for last-write changes;
// here check() compares last-write times of the directory's files against the previous call. Callers already
// poll every 500 ms (lua_manager.cpp init_file_watcher, path.cpp add_file_watcher).
#pragma once

#include <ankerl/unordered_dense.h>
#include <filesystem>
#include <string>
#include <vector>

namespace big
{
	class directory_watcher
	{
	public:
		explicit directory_watcher(const std::filesystem::path& path);
		~directory_watcher() = default;

		directory_watcher(const directory_watcher&)            = delete;
		directory_watcher& operator=(const directory_watcher&) = delete;

		directory_watcher(directory_watcher&& other) noexcept            = default;
		directory_watcher& operator=(directory_watcher&& other) noexcept = default;

		std::vector<std::filesystem::path> check();

	private:
		std::filesystem::path _path;
		ankerl::unordered_dense::map<std::string, std::filesystem::file_time_type> _last_write_times;

		ankerl::unordered_dense::map<std::string, std::filesystem::file_time_type> scan() const;
	};
} // namespace big
