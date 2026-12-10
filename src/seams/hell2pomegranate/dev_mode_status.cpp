// Hell2Pomegranate: the dev mode hot reload status (#111 "Dev mode overlay"). See dev_mode_status.hpp.
#include "hell2pomegranate/dev_mode_status.hpp"

#include <cstdio>
#include <ctime>
#include <mutex>

namespace h2_dev_mode_status
{
	namespace
	{
		std::mutex g_mutex;
		status     g_status;

		// The current local time as std::tm. localtime_r keeps the conversion thread-safe, like the crash report
		// time code. A zero time on failure leaves the fields zero; the menu shows it as 00:00:00.
		std::tm now_tm()
		{
			const auto now = std::time(nullptr);
			std::tm  t{};
			localtime_r(&now, &t);
			return t;
		}
	} // namespace

	void record_reload(const std::string& guid)
	{
		std::scoped_lock lock(g_mutex);
		g_status.last_reload_guid = guid;
		g_status.last_reload_time = now_tm();
		g_status.has_reload       = true;
	}

	void record_rebuild()
	{
		std::scoped_lock lock(g_mutex);
		g_status.last_rebuild_time = now_tm();
		g_status.has_rebuild       = true;
	}

	void record_problem(const std::string& guid, const std::string& problem)
	{
		std::scoped_lock lock(g_mutex);
		if (problem.empty())
		{
			g_status.problems.erase(guid); // the folders of this mod can be read again
		}
		else
		{
			g_status.problems[guid] = problem;
		}
	}

	status take_snapshot()
	{
		std::scoped_lock lock(g_mutex);
		return g_status;
	}

	void reset()
	{
		std::scoped_lock lock(g_mutex);
		g_status = status{};
	}

	std::string time_text(const std::tm& time)
	{
		char buffer[16];
		std::snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d", time.tm_hour, time.tm_min, time.tm_sec);
		return std::string(buffer);
	}
} // namespace h2_dev_mode_status
