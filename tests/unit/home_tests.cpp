#include "test.hpp"

#include "home.h"

#include <cstdlib>
#include <string>

using namespace h2test;

TEST("the home folder does not fall back to tmp")
{
	CHECK(std::string(h2_home_from("/Users/player", "/Users/other")) == "/Users/player");
	CHECK(std::string(h2_home_from("", "/Users/other")) == "/Users/other");
	CHECK(std::string(h2_home_from(nullptr, "/Users/other")) == "/Users/other");
	CHECK(h2_home_from(nullptr, nullptr) == nullptr);
	CHECK(h2_home_from("", "") == nullptr);
	const char *env = std::getenv("HOME");
	const char *home = h2_home_dir();
	CHECK(env != nullptr);
	CHECK(home != nullptr);
	CHECK(std::string(home) == env);
}
