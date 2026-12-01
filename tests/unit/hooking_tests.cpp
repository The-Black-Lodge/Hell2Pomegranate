// Hook queue behaviour without installing into a real game function.
#include "test.hpp"

#include "hooks/hooking.hpp"

using namespace h2test;

static int stub_detour()
{
	return 7;
}

TEST("hook helpers queue until a real target is installed")
{
	CHECK(big::hooking::get_original<stub_detour>() == nullptr);

	// Queue only. Do not execute_queue/add_now with a null target here: that path logs through AsyncLogger
	// before the logger tests have started it.
	big::hooking::detour_hook_helper::add_queue<stub_detour>("stub", nullptr);
	CHECK(big::hooking::get_original<stub_detour>() == nullptr);
}
