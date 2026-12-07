// Crash reports (#81). The crash cases run in a child process (this test binary with --crash-child), which crashes
// on purpose. Each child first installs a test handler, so our handler passes the crash on to it, and the child exits
// with a known code. No child stops with a signal, so macOS makes no crash report for the tests.
#include "test.hpp"

#include "crash_report.h"

#include <cstdint>
#include <cstring>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;

using namespace h2test;
namespace fs = std::filesystem;

namespace
{
	constexpr time_t k_fixed_time = 1'700'000'000; // 2023-11-14 22:13:20 UTC
	constexpr pid_t k_fixed_pid   = 4242;
	const std::string k_fixed_name = "crash-20231114-221320-4242";

	int g_exit_code = 0;

	void exit_with_code(int, siginfo_t*, void*)
	{
		_exit(g_exit_code);
	}

	// The handler that ours passes the crash on to.
	void set_previous_handler(int sig, int code)
	{
		g_exit_code = code;
		struct sigaction sa
		{
		};
		sa.sa_sigaction = exit_with_code;
		sa.sa_flags     = SA_SIGINFO;
		sigaction(sig, &sa, nullptr);
	}

	__attribute__((noinline)) void h2_crash_test_fault()
	{
		*(volatile int*)(uintptr_t)8 = 1;
	}

	struct child_result
	{
		bool started   = false;
		bool exited    = false;
		int exit_code  = -1;
		int signal     = 0;
	};

	child_result run_child(const std::string& name, const fs::path& dir, const fs::path& fallback, const fs::path& log)
	{
		char exe[4096];
		uint32_t size = sizeof exe;
		child_result result;
		if (_NSGetExecutablePath(exe, &size) != 0)
		{
			return result;
		}
		std::vector<std::string> args = {exe, "--crash-child", name, dir.string(), fallback.string(), log.string()};
		std::vector<char*> argv;
		for (auto& a : args)
		{
			argv.push_back(a.data());
		}
		argv.push_back(nullptr);
		pid_t pid = 0;
		if (posix_spawn(&pid, exe, nullptr, nullptr, argv.data(), environ) != 0)
		{
			return result;
		}
		result.started = true;
		int status     = 0;
		if (waitpid(pid, &status, 0) != pid)
		{
			return result;
		}
		result.exited    = WIFEXITED(status);
		result.exit_code = result.exited ? WEXITSTATUS(status) : -1;
		result.signal    = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
		return result;
	}

	std::vector<fs::path> reports(const fs::path& dir)
	{
		std::vector<fs::path> found;
		std::error_code ec;
		for (const auto& entry : fs::directory_iterator(dir, ec))
		{
			if (h2_crash_name_recognized(entry.path().filename().c_str()) && !fs::is_symlink(entry.symlink_status()))
			{
				found.push_back(entry.path());
			}
		}
		std::sort(found.begin(), found.end());
		return found;
	}

	bool has(const std::string& text, const std::string& part)
	{
		return text.find(part) != std::string::npos;
	}

	struct crash_case
	{
		fs::path dir, fallback, log;
	};

	crash_case new_case(const std::string& name)
	{
		const auto base = new_folder(name);
		crash_case c{base / "mods", base / "logs", base / "LogOutput.log"};
		fs::create_directories(c.dir);
		fs::create_directories(c.fallback);
		std::string log;
		for (int i = 0; i < 5000; i++)
		{
			log += "an old log line " + std::to_string(i) + "\n";
		}
		write(c.log, log + "THE LAST LOG LINE\n");
		return c;
	}
} // namespace

int h2test::crash_child(int argc, char** argv)
{
	if (argc < 6)
	{
		return 2;
	}
	const std::string name = argv[2];
	h2_crash_set_folders(argv[3], argv[4]);
	h2_crash_set_logs(argv[5], nullptr);
	h2_crash_set_header("TEST HEADER LINE\n");
	h2_crash_set_mod_list("Author-TestMod 1.2.3\n");
	h2_crash_note_lua("Author-TestMod", "main.lua, loading");
	if (name == "segv-fixed" || name == "limit")
	{
		h2_crash_set_identity_for_tests(k_fixed_time, 0, k_fixed_pid);
	}
	if (name == "limit")
	{
		h2_crash_set_limit_for_tests(4096);
	}

	if (name == "segv" || name == "segv-fixed" || name == "limit")
	{
		set_previous_handler(SIGSEGV, 77);
		set_previous_handler(SIGBUS, 77);
		h2_crash_install();
		h2_crash_test_fault();
		return 3;
	}
	if (name == "panic-then-abort")
	{
		set_previous_handler(SIGABRT, 78);
		h2_crash_install();
		h2_crash_report_event("Lua panic", "boom\nsecond line", "stack traceback:\n\t[C]: in function 'error'");
		abort();
	}
	if (name == "terminate")
	{
		set_previous_handler(SIGABRT, 79);
		h2_crash_install();
		h2_crash_install_terminate();
		throw std::runtime_error("a bad thing");
	}
	return 4;
}

TEST("crash report numbers are formatted without printf")
{
	char b[32];
	CHECK(h2_crash_format_hex(b, 0, 0) == 3 && std::string(b) == "0x0");
	CHECK(h2_crash_format_hex(b, 0xabc, 8) && std::string(b) == "0x00000abc");
	CHECK(h2_crash_format_hex(b, UINT64_MAX, 16) && std::string(b) == "0xffffffffffffffff");
	CHECK(h2_crash_format_dec(b, 0) == 1 && std::string(b) == "0");
	CHECK(h2_crash_format_dec(b, 1234567890123LL) && std::string(b) == "1234567890123");
	CHECK(h2_crash_format_dec(b, -42) && std::string(b) == "-42");
	CHECK(h2_crash_format_dec(b, INT64_MIN) && std::string(b) == "-9223372036854775808");
}

TEST("crash report names have the local date, time and process id")
{
	char name[96];
	CHECK(h2_crash_format_name(name, sizeof name, k_fixed_time, 0, k_fixed_pid, 0));
	CHECK(std::string(name) == k_fixed_name + ".txt");
	CHECK(h2_crash_format_name(name, sizeof name, k_fixed_time, 3600, k_fixed_pid, 0));
	CHECK(std::string(name) == "crash-20231114-231320-4242.txt");
	CHECK(h2_crash_format_name(name, sizeof name, k_fixed_time, -23 * 3600, k_fixed_pid, 7));
	CHECK(std::string(name) == "crash-20231113-231320-4242-7.txt");
	CHECK(h2_crash_format_name(name, 10, k_fixed_time, 0, k_fixed_pid, 0) == 0);

	// The same date as gmtime_r, for many times and offsets.
	int wrong = 0;
	for (long long t = 0; t < 4'200'000'000LL; t += 7'777'777)
	{
		for (long offset : {-36000L, 0L, 19800L, 50400L})
		{
			time_t local = (time_t)(t + offset);
			struct tm tm;
			gmtime_r(&local, &tm);
			char expected[64];
			std::strftime(expected, sizeof expected, "crash-%Y%m%d-%H%M%S-1.txt", &tm);
			h2_crash_format_name(name, sizeof name, (time_t)t, offset, 1, 0);
			wrong += std::string(name) != expected;
		}
	}
	CHECK(wrong == 0);
}

TEST("crash report names are recognized exactly")
{
	CHECK(h2_crash_name_recognized("crash-20231114-221320-4242.txt"));
	CHECK(h2_crash_name_recognized("crash-20231114-221320-4242-1.txt"));
	CHECK(h2_crash_name_recognized("crash-20231114-221320-4242-99.txt"));
	CHECK(!h2_crash_name_recognized("crash-20231114-221320-4242-100.txt"));
	CHECK(!h2_crash_name_recognized("crash-20231114-221320-.txt"));
	CHECK(!h2_crash_name_recognized("crash-2023111-221320-4242.txt"));
	CHECK(!h2_crash_name_recognized("crash-20231114-221320-4242.log"));
	CHECK(!h2_crash_name_recognized("crash-20231114-221320-42a2.txt"));
	CHECK(!h2_crash_name_recognized("../crash-20231114-221320-4242.txt"));
	CHECK(!h2_crash_name_recognized("probe-20231114-221320-4242.log"));
	CHECK(!h2_crash_name_recognized(""));
	CHECK(!h2_crash_name_recognized(nullptr));
}

TEST("system information names macOS and the CPU")
{
	char text[512];
	CHECK(h2_crash_system_info(text, sizeof text) > 0);
	CHECK(has(text, "macOS: "));
	CHECK(has(text, "CPU: "));
	CHECK(h2_crash_system_info(text, 8) < 8);
}

TEST("a crash writes a report and passes the signal on")
{
	const auto c = new_case("crash-segv");
	const auto r = run_child("segv", c.dir, c.fallback, c.log);
	CHECK(r.started);
	CHECK_FOR(r.exited && r.exit_code == 77, "exit " + std::to_string(r.exit_code) + " signal " + std::to_string(r.signal));
	const auto found = reports(c.dir);
	CHECK(found.size() == 1);
	if (found.size() != 1)
	{
		return;
	}
	const auto text = read(found[0]);
	CHECK(has(text, "Hell2Pomegranate crash report"));
	CHECK(has(text, "TEST HEADER LINE"));
	CHECK(has(text, "Type: signal"));
	CHECK(has(text, "Signal: SIGSEGV (11)") || has(text, "Signal: SIGBUS (10)"));
	CHECK(has(text, "Fault address: 0x0000000000000008"));
	CHECK(has(text, "(main thread)"));
	CHECK(has(text, "== Registers ==") && has(text, "x28") && has(text, "pc   0x"));
	CHECK(has(text, "== Stack trace ==\n0   0x"));
	CHECK(has(text, "h2_tests + 0x"));
	CHECK(has(text, "Author-TestMod: main.lua, loading"));
	CHECK(has(text, "== Mods ==\nAuthor-TestMod 1.2.3"));
	CHECK(has(text, "== Images ==") && has(text, "/h2_tests\n"));
	CHECK(has(text, "THE LAST LOG LINE"));
	CHECK(!has(text, "an old log line 100\n"));
	CHECK(has(text, "== Symbol names ==") && has(text, "h2_crash_test_fault"));
	CHECK(has(text, "== End =="));
	CHECK(text.size() <= H2_CRASH_MAX_REPORT);
	// The report path is also added to the mod log.
	CHECK(has(read(c.log), "[Hell2Pomegranate] crash report: " + found[0].string()));
	CHECK(reports(c.fallback).empty());
}

TEST("two crash reports in the same second both stay")
{
	const auto c = new_case("crash-same-second");
	const auto first  = run_child("segv-fixed", c.dir, c.fallback, c.log);
	const auto second = run_child("segv-fixed", c.dir, c.fallback, c.log);
	CHECK(first.exit_code == 77 && second.exit_code == 77);
	const auto found = reports(c.dir);
	CHECK(found.size() == 2);
	CHECK(fs::exists(c.dir / (k_fixed_name + ".txt")));
	CHECK(fs::exists(c.dir / (k_fixed_name + "-1.txt")));
}

TEST("a crash report never writes into an existing file or through a link")
{
	const auto c      = new_case("crash-existing");
	const auto target = c.dir.parent_path() / "target.txt";
	write(c.dir / (k_fixed_name + ".txt"), "OLD REPORT");
	write(target, "TARGET");
	fs::create_symlink(target, c.dir / (k_fixed_name + "-1.txt"));
	const auto r = run_child("segv-fixed", c.dir, c.fallback, c.log);
	CHECK(r.exit_code == 77);
	CHECK(read(c.dir / (k_fixed_name + ".txt")) == "OLD REPORT");
	CHECK(read(target) == "TARGET");
	CHECK(fs::is_symlink(c.dir / (k_fixed_name + "-1.txt")));
	CHECK(has(read(c.dir / (k_fixed_name + "-2.txt")), "Signal: SIG"));
}

TEST("a crash report goes in the second folder if the mod folder is missing")
{
	const auto c = new_case("crash-fallback");
	const auto r = run_child("segv", c.dir / "missing", c.fallback, c.log);
	CHECK(r.exit_code == 77);
	CHECK(!fs::exists(c.dir / "missing"));
	CHECK(reports(c.fallback).size() == 1);
}

TEST("a crash report stops at its size limit")
{
	const auto c = new_case("crash-limit");
	const auto r = run_child("limit", c.dir, c.fallback, c.log);
	CHECK(r.exit_code == 77);
	const auto text = read(c.dir / (k_fixed_name + ".txt"));
	CHECK(text.size() <= 4096);
	CHECK(text.size() > 3000);
	CHECK(has(text, "[The report is at its size limit. The rest is not included.]"));
	CHECK(has(text, "TEST HEADER LINE"));
}

TEST("one report for each process: a Lua panic, then an abort")
{
	const auto c = new_case("crash-panic");
	const auto r = run_child("panic-then-abort", c.dir, c.fallback, c.log);
	CHECK_FOR(r.exit_code == 78, "exit " + std::to_string(r.exit_code) + " signal " + std::to_string(r.signal));
	const auto found = reports(c.dir);
	CHECK(found.size() == 1);
	if (found.size() != 1)
	{
		return;
	}
	const auto text = read(found[0]);
	CHECK(has(text, "Type: Lua panic"));
	CHECK(has(text, "Message: boom\nsecond line"));
	CHECK(has(text, "== Lua traceback ==\nstack traceback:"));
	CHECK(!has(text, "== Registers =="));
	CHECK(has(text, "== Stack trace ==\n0   0x"));
	CHECK(has(text, "== End ==\nLater event: signal SIGABRT\n"));
}

TEST("an uncaught C++ exception writes a report")
{
	const auto c = new_case("crash-terminate");
	const auto r = run_child("terminate", c.dir, c.fallback, c.log);
	CHECK_FOR(r.exit_code == 79, "exit " + std::to_string(r.exit_code) + " signal " + std::to_string(r.signal));
	const auto found = reports(c.dir);
	CHECK(found.size() == 1);
	if (found.size() != 1)
	{
		return;
	}
	const auto text = read(found[0]);
	CHECK(has(text, "Type: C++ exception"));
	CHECK(has(text, "uncaught exception of type std::runtime_error: a bad thing"));
	CHECK(has(text, "Later event: signal SIGABRT"));
}

