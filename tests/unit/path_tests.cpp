// Tests for paths with special characters, and long paths. They run the console's shell commands with harmless test
// programs. They never open the console.
#include "test.hpp"

#include "console.h"
#include "file_manager/file_manager.hpp"
#include "hell2pomegranate/game_path.hpp"
#include "hell2pomegranate/saved_logs.hpp"

#include <array>
#include <cstdlib>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace h2test;
namespace fs = std::filesystem;

// Takes ownership of text from console.c.
static std::string take(char* text)
{
	std::string out = text ? text : "(none)";
	std::free(text);
	return out;
}

static void make_program(const fs::path& path, const std::string& text)
{
	write(path, text);
	chmod(path.c_str(), 0755);
}

// Runs a program with only a test folder in its PATH, and returns its exit status.
static int run(std::vector<std::string> args, const fs::path& folder, const fs::path& bin)
{
	std::vector<char*> argv;
	for (auto& arg : args)
	{
		argv.push_back(arg.data());
	}
	argv.push_back(nullptr);
	std::string path = "PATH=" + bin.string();
	char* env[]      = {path.data(), nullptr};
	pid_t pid;
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
	const auto old = fs::current_path();
	fs::current_path(folder);
	const int error = posix_spawn(&pid, args[0].c_str(), &actions, nullptr, argv.data(), env);
	fs::current_path(old);
	posix_spawn_file_actions_destroy(&actions);
	int status = 0;
	if (error || waitpid(pid, &status, 0) != pid || !WIFEXITED(status))
	{
		return -1;
	}
	return WEXITSTATUS(status);
}

// Each of these makes a file named "bad" if a shell runs it.
static std::vector<std::string> unsafe_names()
{
	std::vector<std::string> names = special_names();
	for (const char* name : {"$(touch bad)", "`touch bad`", "\"; touch bad; \"", "'; touch bad; '", "x' $(touch bad) 'x", "& touch bad &",
	         "| touch bad", "\\", "\\'; touch bad; \\'", "${HOME}", "!!", "-rf", "*", "</string><string>touch bad", "&lt;&amp;", "%s%n%d"})
	{
		names.push_back(name);
	}
	return names;
}

TEST("a shell treats a quoted path as plain text")
{
	for (const auto& name : unsafe_names())
	{
		const auto folder = new_folder("quote");
		const auto quoted = take(h2_shell_quote(name.c_str()));
		for (const char* shell : {"/bin/bash", "/bin/zsh", "/bin/sh"})
		{
			const auto out = folder / "out";
			CHECK_FOR(run({shell, "-c", "printf %s " + quoted + " > out"}, folder, "/usr/bin:/bin") == 0, name);
			CHECK_FOR(read(out) == name, name);
			CHECK_FOR(!fs::exists(folder / "bad"), name);
		}
	}
	for (const char* bad : {"new\nline", "return\r", "escape\x1b", "delete\x7f", "\t"})
	{
		CHECK_FOR(h2_shell_quote(bad) == nullptr, bad);
		CHECK_FOR(h2_console_script(bad, 1) == nullptr, bad);
		CHECK_FOR(h2_console_settings(bad) == nullptr, bad);
	}
}

TEST("the console script only shows its log")
{
	for (const auto& name : unsafe_names())
	{
		if (name.find('/') != std::string::npos)
		{
			continue; // not possible in a folder name
		}
		const auto folder = new_folder("script");
		const auto log    = folder / name / "probe.log";
		write(log, "the log");

		// Test versions of the programs. The game isn't running, so the script ends right away.
		const auto bin = folder / "bin";
		// The test tail saves its arguments and its process id, and then waits, as the real tail -F does.
		make_program(bin / "tail", "#!/bin/bash\nprintf '%s\\n' \"$@\" > '" + (folder / "saving").string() + "'\necho $$ > '"
		                            + (folder / "tail-pid").string() + "'\n/bin/mv '" + (folder / "saving").string() + "' '"
		                            + (folder / "tail-args").string() + "'\nexec /bin/sleep 30\n");
		make_program(bin / "sleep", "#!/bin/bash\n"
		                            // The script stops tail after this, so wait until tail has saved what it was given.
		                            "for i in {1..500}; do [ -e '" + (folder / "tail-args").string() + "' ] && exit 0; /bin/sleep 0.01; done\n");
		make_program(bin / "touch", "#!/bin/bash\nexec /usr/bin/touch \"$@\"\n");
		const auto script = folder / "console.command";
		make_program(script, take(h2_console_script(log.c_str(), 99999999)));

		// With color, tail sends its lines to awk (#141). With NO_COLOR, there is no awk. tail gets the same arguments.
		for (const bool no_color : {false, true})
		{
			fs::remove(folder / "tail-args");
			std::vector<std::string> args{"/bin/bash", script.string()};
			if (no_color)
			{
				args.insert(args.begin(), {"/usr/bin/env", "NO_COLOR=1"});
			}
			CHECK_FOR(run(args, folder, bin) == 0, name);
			CHECK_FOR(read(folder / "tail-args") == "-n\n+1\n-F\n" + log.string() + "\n", name);
			// The script stopped tail. It can take a moment to go.
			const pid_t tail_pid = std::stoi(read(folder / "tail-pid"));
			bool stopped = false;
			for (int i = 0; i < 200 && !stopped; i++)
			{
				stopped = kill(tail_pid, 0) != 0;
				if (!stopped)
				{
					usleep(10000);
				}
			}
			CHECK_FOR(stopped, name);
			CHECK_FOR(!fs::exists(folder / "bad"), name);
		}
	}
}

// Runs the console color program on the lines and returns what it shows.
static std::string colored(const std::string& lines)
{
	const auto folder = new_folder("colors");
	write(folder / "colors.awk", h2_console_colors);
	write(folder / "in.log", lines);
	CHECK(run({"/bin/bash", "-c", "/usr/bin/awk -f colors.awk in.log > out"}, folder, "/usr/bin:/bin") == 0);
	return read(folder / "out");
}

TEST("the console shows the time in gray and each level tag in its own color")
{
	const std::string gray = "\x1b[90m", blue = "\x1b[34m", green = "\x1b[32m", yellow = "\x1b[33m", red = "\x1b[31m";
	const std::string reset = "\x1b[0m";
	const auto paint = [&](const std::string& color, const std::string& text) { return color + text + reset; };

	// The loader and mods: the time, then the tag in the color of its level. The text has no color.
	CHECK(colored("[12:46:05.921125][DEBUG/logger.cpp:120] Using simple logger.\n")
	      == paint(gray, "[12:46:05.921125]") + paint(blue, "[DEBUG/logger.cpp:120]") + " Using simple logger.\n");
	CHECK(colored("[20:36:58.8224049][INFO/lua_module.cpp:154] Loading X\n")
	      == paint(gray, "[20:36:58.8224049]") + paint(green, "[INFO/lua_module.cpp:154]") + " Loading X\n");
	CHECK(colored("[12:46:05.942747][WARNING/dev_data_session.cpp:71] no local mod\n")
	      == paint(gray, "[12:46:05.942747]") + paint(yellow, "[WARNING/dev_data_session.cpp:71]") + " no local mod\n");
	CHECK(colored("[20:54:1.1994950][ERROR/lua_manager.cpp:558] main.lua:5: [x] on purpose\n")
	      == paint(gray, "[20:54:1.1994950]") + paint(red, "[ERROR/lua_manager.cpp:558]") + " main.lua:5: [x] on purpose\n");

	// The game: the date and time, then its level word.
	CHECK(colored("2026-12-12 11:42:35 [MainThread      ]     UnixFileSystem.cpp:94     ERR| Error opening file\n")
	      == paint(gray, "2026-12-12 11:42:35") + " [MainThread      ]     UnixFileSystem.cpp:94     " + paint(red, "ERR|")
	             + " Error opening file\n");
	CHECK(colored("2026-12-12 11:42:35 [MainThread      ]   SDL2_GamePad.cpp:356   INFO| SDL Version\n")
	      == paint(gray, "2026-12-12 11:42:35") + " [MainThread      ]   SDL2_GamePad.cpp:356   " + paint(green, "INFO|") + " SDL Version\n");
	CHECK(colored("2026-12-12 11:42:35 [Main] A.cpp:1 WARN| w\n") == paint(gray, "2026-12-12 11:42:35") + " [Main] A.cpp:1 " + paint(yellow, "WARN|") + " w\n");
	CHECK(colored("2026-12-12 11:42:35 [Main] A.cpp:1 DBG| d\n") == paint(gray, "2026-12-12 11:42:35") + " [Main] A.cpp:1 " + paint(blue, "DBG|") + " d\n");

	// The probe: the time only.
	CHECK(colored("12:46:05.887 [pid 54432] rom: installing hooks\n") == paint(gray, "12:46:05.887") + " [pid 54432] rom: installing hooks\n");

	// Other lines do not change. A level that the loader does not use keeps its tag without color.
	for (const std::string line : {"[S_API] SteamAPI_Init(): Loaded OK.\n", "stack traceback:\n", "\t[C]: in function 'error'\n",
	                               "Setting breakpad minidump AppID = 1145350\n", ""})
	{
		CHECK_FOR(colored(line) == line, line);
	}
	CHECK(colored("[12:46:05.1][TRACE/x.cpp:1] t\n") == paint(gray, "[12:46:05.1]") + "[TRACE/x.cpp:1] t\n");
}

TEST("the Terminal settings only run the script")
{
	for (const auto& name : unsafe_names())
	{
		if (name.find('/') != std::string::npos)
		{
			continue;
		}
		const auto folder = new_folder("settings");
		const auto script = folder / name / "console.command";
		make_program(script, "#!/bin/bash\necho ran > '" + (folder / "ran").string() + "'\n");
		const auto settings = folder / "console.terminal";
		write(settings, take(h2_console_settings(script.c_str())));

		// Read the command the way Terminal does, then run it in the shells that Terminal can use.
		CHECK_FOR(run({"/usr/bin/plutil", "-lint", settings.string()}, folder, "/usr/bin:/bin") == 0, name);
		CHECK_FOR(run({"/usr/bin/plutil", "-extract", "CommandString", "raw", "-o", (folder / "command").string(), settings.string()}, folder, "/usr/bin:/bin") == 0, name);
		auto command = read(folder / "command");
		if (command.ends_with('\n'))
		{
			command.pop_back();
		}
		CHECK_FOR(command == "exec " + take(h2_shell_quote(script.c_str())), name);
		for (const char* shell : {"/bin/bash", "/bin/zsh"})
		{
			fs::remove(folder / "ran");
			CHECK_FOR(run({shell, "-c", command}, folder, "/usr/bin:/bin") == 0, name);
			CHECK_FOR(read(folder / "ran") == "ran\n", name);
			CHECK_FOR(!fs::exists(folder / "bad"), name);
		}
	}
}

TEST("long paths are never cut short")
{
	const std::string path = "/" + std::string(20000, 'x') + "/end";
	CHECK(take(h2_format("%s/probe.log", path.c_str())) == path + "/probe.log");
	CHECK(take(h2_console_script(path.c_str(), 1)).find("'" + path + "'") != std::string::npos);
	CHECK(take(h2_console_settings(path.c_str())).find("'" + path + "'") != std::string::npos);
}

TEST("a path is only copied to a game buffer if all of it fits")
{
	for (const std::size_t length : {std::size_t(0), std::size_t(1), k_game_path_size - 2, k_game_path_size - 1, k_game_path_size, k_game_path_size + 1, std::size_t(5000)})
	{
		// The bytes after the buffer show if anything is written past its end.
		std::array<char, k_game_path_size + 16> memory;
		memory.fill('#');
		std::strcpy(memory.data(), "the game's path");
		const auto before = memory;
		const std::string path(length, 'x');
		const bool fits = length < k_game_path_size;
		CHECK(h2_copy_game_path(memory.data(), path) == fits);
		CHECK(fits ? path == memory.data() : memory == before);
		CHECK(std::string(memory.data() + k_game_path_size, 16) == std::string(16, '#'));
	}
	// The limit is in bytes, not letters.
	std::array<char, k_game_path_size> memory{};
	std::string letters;
	for (int i = 0; i < 171; i++)
	{
		letters += "日";
	}
	CHECK(letters.size() == 513 && !h2_copy_game_path(memory.data(), letters));
	for (const auto& name : special_names())
	{
		CHECK_FOR(h2_copy_game_path(memory.data(), "/Users/" + name + "/file") && std::string(memory.data()) == "/Users/" + name + "/file", name);
	}
}

// ---- Deleting and replacing files ----

TEST("log cleanup only finds its own logs, and never follows links")
{
	const std::string log = "11-30-2026-10-20-30_LogOutput";
	for (const std::string& name : std::vector<std::string>{log + ".log", log + "-1.log", log + "-999.log"})
	{
		CHECK_FOR(h2_is_saved_log_name(name), name);
	}
	for (const std::string& name : std::vector<std::string>{std::string(), std::string(".log"), std::string("notes.log"), std::string("LogOutput.log"), log, log + ".txt", log + "-.log",
	         log + "-x.log", log + "-12345.log", log + "2.log", "x" + log + ".log", "11-30-2026-10-20-3x_LogOutput.log", log + ".log.txt"})
	{
		CHECK_FOR(!h2_is_saved_log_name(name), name);
	}
	for (const auto& name : special_names())
	{
		const auto root = new_folder(name);
		const auto outside = root / "outside";
		write(outside / (log + ".log"), "theirs");
		write(root / "backup" / (log + ".log"), "ours");
		write(root / "backup" / "notes.log", "theirs");
		write(root / "backup" / "folder" / (log + ".log"), "theirs");
		fs::create_directories(root / "backup" / (log + "-5.log"));
		fs::create_directory_symlink(outside, root / "backup" / "link");
		fs::create_symlink(outside / (log + ".log"), root / "backup" / (log + "-2.log"));
		fs::create_directory_symlink(outside, root / "backup-link");
		CHECK_FOR(h2_saved_logs(root / "backup") == std::vector<fs::path>{root / "backup" / (log + ".log")}, name);
		CHECK_FOR(h2_saved_logs(root / "backup-link").empty(), name);
		CHECK_FOR(h2_saved_logs(root / "missing").empty() && !fs::exists(root / "missing"), name);
	}
}

TEST("files are never replaced by a move, or deleted to make a folder")
{
	for (const auto& name : special_names())
	{
		const auto root = new_folder(name);
		big::g_file_manager.init(root);
		write(root / "backup" / "old.log", "first");
		write(root / "target", "theirs");
		fs::create_symlink(root / "target", root / "backup" / "old-1.log");
		write(root / "LogOutput.log", "second");
		big::g_file_manager.get_project_file("./LogOutput.log").move("./backup/old.log");
		CHECK_FOR(read(root / "backup" / "old.log") == "first" && read(root / "target") == "theirs", name);
		CHECK_FOR(read(root / "backup" / "old-2.log") == "second", name);

		write(root / "plugins_data", "a user's file");
		bool refused = false;
		try
		{
			big::g_file_manager.get_project_folder("plugins_data");
		}
		catch (const std::runtime_error&)
		{
			refused = true;
		}
		CHECK_FOR(refused && read(root / "plugins_data") == "a user's file", name);

		const auto outside = root / "outside";
		write(outside / "settings", "theirs");
		fs::create_symlink(outside / "settings", root / "config.cfg");
		CHECK_FOR(!h2_can_replace_file(root / "config.cfg"), name);
		CHECK_FOR(h2_can_replace_file(root / "missing.cfg") && h2_can_replace_file(root / "plugins_data"), name);
		CHECK_FOR(read(outside / "settings") == "theirs", name);
	}
}

TEST("project paths stay under the base folder")
{
	const auto root = new_folder("base");
	big::g_file_manager.init(root);
	bool absolute_refused = false;
	try
	{
		big::g_file_manager.get_project_file("/tmp/out.log");
	}
	catch (const std::invalid_argument&)
	{
		absolute_refused = true;
	}
	CHECK(absolute_refused);

	bool parent_refused = false;
	try
	{
		big::g_file_manager.get_project_folder("../escape");
	}
	catch (const std::invalid_argument&)
	{
		parent_refused = true;
	}
	CHECK(parent_refused);

	write(root / "source.log", "keep");
	write(root / "backup" / "copy.log", "first");
	big::g_file_manager.get_project_file("source.log").copy("backup/copy.log");
	CHECK(read(root / "backup" / "copy.log") == "first");
	CHECK(read(root / "backup" / "copy-1.log") == "keep");
	CHECK(read(root / "source.log") == "keep");
}

TEST("a failed log move does not empty the old log")
{
	for (const auto& name : special_names())
	{
		const auto root = new_folder(name);
		const auto log = root / "LogOutput.log";
		write(log, "keep this run");
		write(root / "backup", "not a folder");
		// The backup folder is a file, so a move into it cannot work. The new log path must leave the old file alone.
		CHECK_FOR(h2_new_log_path(log) == root / "LogOutput-1.log", name);
		CHECK_FOR(read(log) == "keep this run", name);

		const auto outside = root / "outside.log";
		write(outside, "theirs");
		fs::remove(log);
		fs::create_symlink(outside, log);
		CHECK_FOR(h2_new_log_path(log).empty(), name);
		CHECK_FOR(read(outside) == "theirs", name);
	}
}
