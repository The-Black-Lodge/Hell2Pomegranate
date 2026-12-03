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
