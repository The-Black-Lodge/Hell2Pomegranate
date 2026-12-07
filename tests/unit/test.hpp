// A very small test helper. Each TEST runs in main.cpp, and CHECK reports a failure without stopping.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace h2test
{
	struct test
	{
		const char* name;
		std::function<void()> run;
	};

	std::vector<test>& tests();
	void check(bool ok, const char* text, const char* file, int line, const std::string& note);

	// A new folder inside this run's test folder.
	std::filesystem::path new_folder(const std::string& name);
	void write(const std::filesystem::path& path, const std::string& text);
	std::string read(const std::filesystem::path& path);

	// Folder names that often cause problems, including both ways of storing an accented letter.
	const std::vector<std::string>& special_names();

	// Runs one case of crash_report_tests.cpp in a child process. It crashes on purpose.
	int crash_child(int argc, char** argv);

	struct add
	{
		add(const char* name, std::function<void()> run)
		{
			tests().push_back({name, std::move(run)});
		}
	};
} // namespace h2test

#define H2_JOIN2(a, b) a##b
#define H2_JOIN(a, b) H2_JOIN2(a, b)
#define TEST(name)                                                                  \
	static void H2_JOIN(h2_test_, __LINE__)();                                      \
	static h2test::add H2_JOIN(h2_add_, __LINE__)(name, H2_JOIN(h2_test_, __LINE__)); \
	static void H2_JOIN(h2_test_, __LINE__)()
#define CHECK(condition) h2test::check((condition), #condition, __FILE__, __LINE__, "")
#define CHECK_FOR(condition, note) h2test::check((condition), #condition, __FILE__, __LINE__, (note))
