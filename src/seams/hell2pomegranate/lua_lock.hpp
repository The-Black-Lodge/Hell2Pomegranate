// The lock on the game's Lua calls (#101). The Mac game runs Lua on worker threads ("LoadTaskScheduler"): at start in
// ScriptManager::InitLua, and in a map load (World::LoadNextMap -> ScriptManager::OnPreThingCreation -> Script::run)
// while the main thread can run Lua too. One Lua state is not safe on two threads at the same time. Hell2Modding holds
// lua_manager_extension::g_manager_mutex in its l_malloc and lua_pcallk hooks (src/main.cpp:1132-1141 @ a800697,
// commit 9826cf2). The mutex is recursive, because Lua calls C functions that call Lua again.
#pragma once

#include <cstddef>
#include <mutex>

namespace h2_lua_lock
{
	using alloc_fn = void* (*)(void* ud, void* ptr, std::size_t osize, std::size_t nsize);

	// Calls the game's l_malloc with the lock held.
	inline void* locked_alloc(std::recursive_mutex& mutex, alloc_fn original, void* ud, void* ptr, std::size_t osize, std::size_t nsize)
	{
		std::scoped_lock lock(mutex);
		return original(ud, ptr, osize, nsize);
	}
} // namespace h2_lua_lock
