// Hell2Pomegranate platform seam for ReturnOfModdingBase src/directory_watcher/directory_watcher.cpp @ 693360501a.
#include "directory_watcher/directory_watcher.hpp"

namespace big
{
	directory_watcher::directory_watcher(const std::filesystem::path& path) :
	    _path(path),
	    _last_write_times(scan())
	{
	}

	ankerl::unordered_dense::map<std::string, std::filesystem::file_time_type> directory_watcher::scan() const
	{
		ankerl::unordered_dense::map<std::string, std::filesystem::file_time_type> times;
		std::error_code ec;
		for (std::filesystem::directory_iterator it(_path, std::filesystem::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
		{
			std::error_code fec;
			if (it->is_regular_file(fec))
			{
				auto t = it->last_write_time(fec);
				if (!fec)
				{
					times[it->path().string()] = t;
				}
			}
		}
		return times;
	}

	std::vector<std::filesystem::path> directory_watcher::check()
	{
		std::vector<std::filesystem::path> modifications;
		auto current = scan();
		for (const auto& [path, time] : current)
		{
			auto it = _last_write_times.find(path);
			if (it == _last_write_times.end() || it->second != time)
			{
				modifications.emplace_back(path);
			}
		}
		_last_write_times = std::move(current);
		return modifications;
	}
} // namespace big
