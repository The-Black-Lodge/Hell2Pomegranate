#include "test.hpp"

#include "game_build.h"

using namespace h2test;

TEST("only a listed game build is tested")
{
	CHECK(h2_game_build_is_tested("1.143476"));
	CHECK(!h2_game_build_is_tested("1.999999"));
	CHECK(!h2_game_build_is_tested("143476"));
	CHECK(!h2_game_build_is_tested(""));
	CHECK(!h2_game_build_is_tested(nullptr));
}
