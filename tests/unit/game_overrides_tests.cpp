// The debug key and V-Sync rules of game_overrides.cpp, with made-up game values.
#include "test.hpp"

#include "hell2pomegranate/game_overrides.hpp"

using namespace h2test;
using namespace h2_game_overrides;

TEST("the debug key rule sets both values to true")
{
	bool debug  = false;
	bool unsafe = false;
	CHECK(force_debug_key_values(&debug, &unsafe) == 2);
	CHECK(debug && unsafe);
}

TEST("the debug key rule changes nothing when both values are already true")
{
	bool debug  = true;
	bool unsafe = true;
	CHECK(force_debug_key_values(&debug, &unsafe) == 0);
	CHECK(debug && unsafe);
}

TEST("the debug key rule skips a null pointer")
{
	bool unsafe = false;
	CHECK(force_debug_key_values(nullptr, &unsafe) == 1);
	CHECK(unsafe);
	CHECK(force_debug_key_values(nullptr, nullptr) == 0);
}

TEST("V-Sync is turned off while the overlay is open and restored when it closes")
{
	vsync_overlay state;
	bool game = true;
	CHECK(vsync_overlay_update(state, true, &game));
	CHECK(!game);
	// Still open: nothing changes on later frames.
	CHECK(!vsync_overlay_update(state, true, &game));
	CHECK(!game);
	CHECK(vsync_overlay_update(state, false, &game));
	CHECK(game);
	// Closed again: nothing changes.
	CHECK(!vsync_overlay_update(state, false, &game));
	CHECK(game);
}

TEST("a V-Sync value that was off stays off after the overlay closes")
{
	vsync_overlay state;
	bool game = false;
	CHECK(!vsync_overlay_update(state, true, &game));
	CHECK(!game);
	CHECK(!vsync_overlay_update(state, false, &game));
	CHECK(!game);
}

TEST("a closed overlay does not touch V-Sync")
{
	vsync_overlay state;
	bool game = true;
	CHECK(!vsync_overlay_update(state, false, &game));
	CHECK(game);
}

TEST("the V-Sync rule ignores a missing game flag")
{
	vsync_overlay state;
	CHECK(!vsync_overlay_update(state, true, nullptr));
	CHECK(!state.suspended);
}

TEST("the V-Sync rule restores the value from when the overlay opened")
{
	vsync_overlay state;
	bool game = true;
	vsync_overlay_update(state, true, &game);
	// The game sets the flag to false while the overlay is open. The rule puts back the value from before.
	game = false;
	CHECK(vsync_overlay_update(state, false, &game));
	CHECK(game);
}
