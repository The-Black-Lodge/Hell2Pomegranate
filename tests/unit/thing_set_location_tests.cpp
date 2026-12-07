#include "test.hpp"

#include "thing_set_location.h"

using namespace h2test;

namespace
{
	float g_x = 0;
	float g_y = 0;
	void *g_thing = nullptr;
	int g_calls = 0;

	void record_set(void *thing, float x, float y)
	{
		g_thing = thing;
		g_x = x;
		g_y = y;
		g_calls++;
	}
} // namespace

TEST("SetLocation uses vtable slot 16")
{
	g_calls = 0;
	void *slots[17] = {};
	slots[16] = reinterpret_cast<void *>(record_set);
	struct object
	{
		void **vtable;
	};
	object unit{slots};
	h2_thing_set_location(&unit, 3.5f, -1.25f);
	CHECK(g_calls == 1);
	CHECK(g_thing == &unit);
	CHECK(g_x == 3.5f);
	CHECK(g_y == -1.25f);

	h2_thing_set_location(nullptr, 1.0f, 1.0f);
	CHECK(g_calls == 1);

	object empty{nullptr};
	h2_thing_set_location(&empty, 1.0f, 1.0f);
	CHECK(g_calls == 1);

	void *missing[17] = {};
	object no_slot{missing};
	h2_thing_set_location(&no_slot, 1.0f, 1.0f);
	CHECK(g_calls == 1);
}
