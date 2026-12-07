// Runs the unit tests. ./run-tests starts this in the sandbox (tests/sandbox.sb).
#include "test.hpp"

#include "hades2/pdb_symbol_map.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

// The real one reads the game's symbols. Tests add only the names they need.
void big::hades2_symbol_map::load_if_needed()
{
	m_loaded = true;
}

namespace h2test
{
	static int g_failed  = 0;
	static int g_checked = 0;

	std::vector<test>& tests()
	{
		static std::vector<test> all;
		return all;
	}

	void check(bool ok, const char* text, const char* file, int line, const std::string& note)
	{
		g_checked++;
		if (!ok)
		{
			g_failed++;
			std::printf("  not ok: %s:%d: %s %s\n", std::filesystem::path(file).filename().c_str(), line, text, note.c_str());
		}
	}

	std::filesystem::path new_folder(const std::string& name)
	{
		static int count = 0;
		const auto path  = std::filesystem::path(std::getenv("H2_TEST_RUN")) / "tmp" / std::to_string(++count) / name;
		std::filesystem::create_directories(path);
		return path;
	}

	void write(const std::filesystem::path& path, const std::string& text)
	{
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	}

	std::string read(const std::filesystem::path& path)
	{
		std::ifstream file(path, std::ios::binary);
		std::stringstream text;
		text << file.rdbuf();
		return text.str();
	}

	const std::vector<std::string>& special_names()
	{
		static const std::vector<std::string> names = {
		    "two words",
		    "it's \"quoted\"",
		    "dollar $HOME `tick`",
		    "semi;colon & more",
		    "caf\xc3\xa9",   // one character
		    "cre\xcc\x80me", // a letter and a separate accent
		    "日本語",
		    "Имя",
		    "שלום",
		    "game 🎮",
		    "long-" + std::string(200, 'x'),
		};
		return names;
	}
} // namespace h2test

int main(int argc, char** argv)
{
	// Stop before any test if this isn't running in its own folder.
	const char* run         = std::getenv("H2_TEST_RUN");
	const char* home        = std::getenv("HOME");
	const std::string start = run ? run : "";
	std::error_code ec;
	if (start.find("/hell2pomegranate-tests-") == std::string::npos || std::filesystem::canonical(start, ec) != start || !home
	    || std::filesystem::canonical(home, ec) != start + "/home")
	{
		std::fprintf(stderr, "The test folder is not safe. Use ./run-tests.\n");
		return 1;
	}
	// A child process that a crash report test started (crash_report_tests.cpp).
	if (argc >= 2 && std::string(argv[1]) == "--crash-child")
	{
		return h2test::crash_child(argc, argv);
	}

	for (const auto& test : h2test::tests())
	{
		const int before = h2test::g_failed;
		try
		{
			test.run();
		}
		catch (const std::exception& e)
		{
			h2test::check(false, "no exception", test.name, 0, e.what());
		}
		if (h2test::g_failed != before)
		{
			std::printf("  failed: %s\n", test.name);
		}
	}
	std::printf("  %zu tests, %d checks, %d failed\n", h2test::tests().size(), h2test::g_checked, h2test::g_failed);
	std::fflush(stdout);
	// Skip static destructors: the borrowed logger's need the loader's shutdown code.
	std::_Exit(h2test::g_failed || h2test::tests().empty() ? 1 : 0);
}

// Linked by mod_state.c in the unit test binary. The real logger lives in loader.c.
extern "C" void logf_(const char*, ...) {}

