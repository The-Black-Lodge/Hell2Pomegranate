#include "test.hpp"

#include "probe_log.h"
#include "version.h"

#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace h2test;
namespace fs = std::filesystem;

static int count_recognized(const fs::path& dir)
{
	int n = 0;
	for (const auto& entry : fs::directory_iterator(dir))
	{
		if (h2_probe_log_recognized(entry.path().filename().c_str()))
		{
			if (fs::is_symlink(entry.path()) && entry.path().filename() == "probe.log")
			{
				continue;
			}
			n++;
		}
	}
	return n;
}

TEST("probe log names include the date and process id")
{
	char* name = h2_probe_log_name(1'700'000'000, 4242);
	CHECK(name != nullptr);
	if (name)
	{
		CHECK(h2_probe_log_recognized(name));
		CHECK(std::string(name).find("4242") != std::string::npos);
		free(name);
	}
	CHECK(h2_probe_log_recognized("probe.log"));
	CHECK(!h2_probe_log_recognized("other.log"));
	CHECK(!h2_probe_log_recognized("probe-log.txt"));
	CHECK(!h2_probe_log_recognized("../probe-20240101-010101-1.log"));
}

TEST("each start gets its own log and keeps ten newest")
{
	const auto folder = new_folder("probe-keep");
	const auto dir = folder / "logs";
	fs::create_directories(dir);
	std::vector<std::string> paths;
	for (int i = 0; i < 12; i++)
	{
		char* name = h2_probe_log_name(1'700'000'000 + i, 1000 + i);
		CHECK(name != nullptr);
		if (!name)
		{
			return;
		}
		const auto path = dir / name;
		free(name);
		write(path, "start " + std::to_string(i) + "\n");
		struct timespec times[2] = {{.tv_sec = static_cast<time_t>(1'700'000'000 + i), .tv_nsec = 0},
			{.tv_sec = static_cast<time_t>(1'700'000'000 + i), .tv_nsec = 0}};
		CHECK(utimensat(AT_FDCWD, path.c_str(), times, 0) == 0);
		paths.push_back(path.string());
	}
	CHECK(h2_probe_log_cleanup(dir.c_str(), paths.back().c_str(), H2_PROBE_KEEP, H2_PROBE_MAX_TOTAL) == 0);
	CHECK(count_recognized(dir) == H2_PROBE_KEEP);
	CHECK(fs::exists(paths.back()));
	CHECK(!fs::exists(paths.front()));
	CHECK(!fs::exists(paths[1]));
	char* current = h2_probe_log_begin(dir.c_str(), 2000, 1'700'000'100);
	CHECK(current != nullptr);
	if (current)
	{
		CHECK(fs::is_symlink(dir / "probe.log"));
		CHECK(count_recognized(dir) <= H2_PROBE_KEEP);
		free(current);
	}
}

TEST("a legacy probe.log becomes one older log")
{
	const auto folder = new_folder("probe-legacy");
	const auto dir = folder / "logs";
	fs::create_directories(dir);
	const auto legacy = dir / "probe.log";
	write(legacy, std::string(100, 'x'));
	char* path = h2_probe_log_begin(dir.c_str(), 7, 1'700'000'100);
	CHECK(path != nullptr);
	if (!path)
	{
		return;
	}
	CHECK(fs::exists(path));
	CHECK(!fs::exists(legacy) || fs::is_symlink(legacy));
	int dated = 0;
	for (const auto& entry : fs::directory_iterator(dir))
	{
		const auto name = entry.path().filename().string();
		if (name.rfind("probe-", 0) == 0 && name.size() > 6)
		{
			dated++;
		}
	}
	CHECK(dated >= 2);
	free(path);
}

TEST("trim keeps the beginning and newest lines")
{
	const auto folder = new_folder("probe-trim");
	const auto log = folder / "probe-20240101-000000-1.log";
	std::string body = "HEAD\n" + std::string(2000, 'a') + "\nTAIL\n";
	write(log, body);
	CHECK(h2_probe_log_trim(log.c_str(), 500, 100, 100) == 0);
	const auto text = read(log);
	CHECK(text.find("HEAD") != std::string::npos);
	CHECK(text.find("TAIL") != std::string::npos);
	CHECK(text.find("left out log lines") != std::string::npos);
	CHECK(text.size() < body.size());
}

TEST("trim keeps an open append handle on the named file")
{
	const auto folder = new_folder("probe-trim-open");
	const auto log = folder / "probe-20240101-000000-3.log";
	std::string body = "HEAD\n" + std::string(2000, 'a') + "\nTAIL\n";
	write(log, body);
	const int fd = open(log.c_str(), O_WRONLY | O_APPEND | O_NOFOLLOW);
	CHECK(fd >= 0);
	CHECK(h2_probe_log_trim(log.c_str(), 500, 100, 100) == 0);
	const char after[] = "AFTER\n";
	CHECK(write(fd, after, sizeof after - 1) == static_cast<ssize_t>(sizeof after - 1));
	CHECK(close(fd) == 0);
	const auto text = read(log);
	CHECK(text.find("HEAD") != std::string::npos);
	CHECK(text.find("TAIL") != std::string::npos);
	CHECK(text.find("left out log lines") != std::string::npos);
	CHECK(text.find("AFTER") != std::string::npos);
	CHECK(text.size() < body.size() + sizeof after);
}

TEST("trim does not follow a link")
{
	const auto folder = new_folder("probe-trim-link");
	const auto real = folder / "real.log";
	const auto link = folder / "probe-20240101-000000-4.log";
	const std::string body(2000, 'b');
	write(real, body);
	std::filesystem::create_symlink(real.filename(), link);
	CHECK(h2_probe_log_trim(link.c_str(), 500, 100, 100) != 0);
	CHECK(read(real) == body);
}

TEST("log trims continue after the first minute")
{
	CHECK(h2_probe_log_trim_due(5));
	CHECK(h2_probe_log_trim_due(15));
	CHECK(h2_probe_log_trim_due(60));
	CHECK(h2_probe_log_trim_due(120));
	CHECK(h2_probe_log_trim_due(3600));
	CHECK(!h2_probe_log_trim_due(0));
	CHECK(!h2_probe_log_trim_due(61));
	CHECK(!h2_probe_log_trim_due(59));
}

TEST("cleanup ignores files it does not recognize and never removes the current log")
{
	const auto folder = new_folder("probe-safe");
	const auto dir = folder / "logs";
	fs::create_directories(dir);
	write(dir / "notes.txt", "keep");
	write(dir / "probe-not-a-log.log", "keep");
	for (int i = 0; i < 15; i++)
	{
		char* older = h2_probe_log_begin(dir.c_str(), 20 + i, 1'700'000'000 + i);
		CHECK(older != nullptr);
		free(older);
	}
	char* path = h2_probe_log_begin(dir.c_str(), 9, 1'700'000'200);
	CHECK(path != nullptr);
	if (!path)
	{
		return;
	}
	CHECK(h2_probe_log_cleanup(dir.c_str(), path, H2_PROBE_KEEP, H2_PROBE_MAX_TOTAL) == 0);
	CHECK(fs::exists(path));
	CHECK(read(dir / "notes.txt") == "keep");
	CHECK(fs::exists(dir / "probe-not-a-log.log"));
	free(path);
}

TEST("a folder that cannot be used still lets begin fail without crashing")
{
	CHECK(h2_probe_log_begin("/dev/null/not-a-dir", 1, time(nullptr)) == nullptr);
	CHECK(h2_probe_log_begin(nullptr, 1, time(nullptr)) == nullptr);
}

TEST("Hell2Pomegranate has one SemVer version constant")
{
	const std::string version = HELL2POMEGRANATE_VERSION;
	CHECK(version.find('.') != std::string::npos);
	CHECK(version.rfind("0.", 0) == 0 || version.rfind("1.", 0) == 0);
	CHECK(version.find('+') == std::string::npos);
}
