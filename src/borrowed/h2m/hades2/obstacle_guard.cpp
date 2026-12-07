// Hell2Pomegranate: borrowed from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE), lines
// 2318-2326 and 3185-3193: the sgg::Obstacle::IsObscuring hook. See obstacle_guard.hpp. Divergences are marked
// "Hell2Pomegranate:".
#include "hades2/obstacle_guard.hpp"
#include "logger/logger.hpp"

#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

// Hell2Pomegranate: the check is in obstacle_guard.hpp, so the tests can use it without the game.
static bool hook_sgg_Obstacle_IsObscuring(void* this_, void* thing)
{
	return h2_obstacle_guard::is_obscuring(this_, thing, big::g_hooking->get_original<hook_sgg_Obstacle_IsObscuring>());
}

void h2_init_obstacle_guard()
{
	static auto ptr = big::hades2_symbol_to_address["sgg::Obstacle::IsObscuring"];
	if (ptr)
	{
		static auto hook_ = big::hooking::detour_hook_helper::add_queue<hook_sgg_Obstacle_IsObscuring>("sgg::Obstacle::IsObscuring", ptr);
	}
	else
	{
		// Hell2Pomegranate: upstream skips this hook without a message.
		LOG(ERROR) << "sgg::Obstacle::IsObscuring not found; obstacles with no animation can crash the game";
	}
}
