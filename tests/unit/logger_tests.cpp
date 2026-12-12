// Logger backup and open behaviour. Uses a temporary project root; never opens the game.
// Failure modes that must not wipe a log (blocked backup folder, links) are covered in path_tests.cpp.
#include "test.hpp"

#include "config/config.hpp"
#include "file_manager/file_manager.hpp"
#include "logger/logger.hpp"
#include "rom/rom.hpp"

#include <AsyncLogger/Logger.hpp>

using namespace h2test;
namespace fs = std::filesystem;

TEST("a successful start moves the old log into backup")
{
	rom::init("Hell2Modding", "Hades II", "rom");
	const auto root = new_folder("logger-backup");
	big::g_file_manager.init(root);
	big::config::init_general();
	write(root / "LogOutput.log", "previous run");

	{
		big::logger log("hell2pomegranate", big::g_file_manager.get_project_file("./LogOutput.log"));
		LOG(INFO) << "logger smoke line\n";
		Logger::FlushQueue();
		log.destroy();
	}
	big::config::general.reset();

	CHECK(fs::exists(root / "LogOutput.log"));
	CHECK(read(root / "LogOutput.log").find("logger smoke line") != std::string::npos);

	bool found_backup = false;
	for (const auto& entry : fs::directory_iterator(root / "backup"))
	{
		if (entry.is_regular_file() && entry.path().filename().string().ends_with("_LogOutput.log"))
		{
			CHECK(read(entry.path()) == "previous run");
			found_backup = true;
		}
	}
	CHECK(found_backup);
}

TEST("the log line time is HH:MM:SS.ffffff (#132)")
{
	std::tm time{};
	time.tm_hour = 22;
	time.tm_min  = 24;
	time.tm_sec  = 5;
	// 1,700,000,005.519641 seconds since the epoch: the fraction is .519641. The old code wrote "22:24:5.5519641".
	CHECK(big::log_time_text(time, 1'700'000'005'519'641LL) == "22:24:05.519641");
	CHECK(big::log_time_text(time, 1'700'000'005'000'001LL) == "22:24:05.000001");

	time.tm_hour = 0;
	time.tm_min  = 0;
	time.tm_sec  = 59;
	CHECK(big::log_time_text(time, 1'700'000'059'999'999LL) == "00:00:59.999999");
	CHECK(big::log_time_text(time, 0) == "00:00:59.000000");
	CHECK(big::log_time_text(time, -1) == "00:00:59.999999"); // before the epoch, the fraction is still in range
}
