// Hell2Pomegranate: borrowed in part from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE): the
// ParseLuaErrorMessageAndAssert hook that logs a Lua traceback when a game script fails. Divergences are marked
// "Hell2Pomegranate:".
#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>
#include <lua/lua_manager.hpp>

#include <cstring>

static void lua_print_traceback()
{
	const auto lua_manager = big::g_lua_manager;
	if (lua_manager && lua_manager->get_module_count())
	{
		sol::state_view(lua_manager->lua_state()).script("if rom and rom.game and rom.game._activeThread then rom.log.warning(debug.traceback(rom.game._activeThread)) else debug.traceback() end");
	}
}

// Hell2Pomegranate: on Mac the function is static (_ZL...) and the compiler dropped its unused lua_State* parameter, whatever
// the demangled name says: its three callers (ScriptManager::Load, l_msghandler, Lua::DoString) pass the message in
// x0 and its length in x1, and the function reads only those. (Upstream's own parameter names, msg and len, match
// this order.) x2 is passed through untouched. The message is logged too; upstream relies on the game's own Windows
// error output for it.
static void hook_ParseLuaErrorMessageAndAssert(const char* message, size_t length, uint64_t unused)
{
	if (message)
	{
		LOG(ERROR) << "Game Lua error: " << std::string(message, strnlen(message, length ? length : 8192));
	}

	lua_print_traceback();

	big::g_hooking->get_original<hook_ParseLuaErrorMessageAndAssert>()(message, length, unused);
}

void h2_init_lua_error_hook()
{
	static auto ptr = big::hades2_symbol_to_address["ParseLuaErrorMessageAndAssert"];
	if (ptr)
	{
		static auto hook_ = big::hooking::detour_hook_helper::add_queue<hook_ParseLuaErrorMessageAndAssert>(
		    "ParseLuaErrorMessageAndAssert for better lua stack traces",
		    ptr);
	}
	else
	{
		LOG(ERROR) << "ParseLuaErrorMessageAndAssert not found; game Lua errors won't be logged";
	}
}
