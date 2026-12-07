// The sgg::Obstacle::IsObscuring guard, with a fake obstacle and a fake game function.
#include "test.hpp"

#include "hades2/obstacle_guard.hpp"

#include <array>
#include <cstring>

using namespace h2test;

namespace
{
	int g_calls        = 0;
	void* g_obstacle   = nullptr;
	void* g_thing      = nullptr;
	bool g_game_result = false;

	bool fake_is_obscuring(void* obstacle, void* thing)
	{
		g_calls++;
		g_obstacle = obstacle;
		g_thing    = thing;
		return g_game_result;
	}

	// Large enough for the animation field. alignas, so the pointer at 0x110 is aligned.
	struct alignas(8) fake_obstacle
	{
		std::array<unsigned char, 0x200> bytes{};

		void set_animation(void* anim)
		{
			std::memcpy(bytes.data() + h2_obstacle_guard::k_anim_offset, &anim, sizeof anim);
		}
	};
} // namespace

TEST("the obstacle guard does not call the game when the obstacle has no animation")
{
	fake_obstacle obstacle;
	int thing = 0;
	g_calls   = 0;

	g_game_result = true;
	CHECK(!h2_obstacle_guard::has_animation(&obstacle));
	CHECK(!h2_obstacle_guard::is_obscuring(&obstacle, &thing, fake_is_obscuring));
	CHECK(g_calls == 0);
}

TEST("the obstacle guard calls the game when the obstacle has an animation")
{
	fake_obstacle obstacle;
	int anim  = 0;
	int thing = 0;
	obstacle.set_animation(&anim);
	g_calls = 0;

	for (const bool result : {true, false})
	{
		g_game_result = result;
		CHECK(h2_obstacle_guard::has_animation(&obstacle));
		CHECK(h2_obstacle_guard::is_obscuring(&obstacle, &thing, fake_is_obscuring) == result);
		CHECK(g_obstacle == &obstacle && g_thing == &thing);
	}
	CHECK(g_calls == 2);

	// Only the animation field counts. Other fields that are not zero do not change the result.
	fake_obstacle other;
	other.bytes.fill(0xff);
	other.set_animation(nullptr);
	CHECK(!h2_obstacle_guard::has_animation(&other));
}

TEST("the obstacle guard reads the animation at the offset of the Mac game")
{
	CHECK(h2_obstacle_guard::k_anim_offset == 0x110);
}
