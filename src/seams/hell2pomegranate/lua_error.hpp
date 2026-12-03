// Hell2Pomegranate: raising Lua errors from borrowed C++ (#19).
//
// The game's Lua raises errors with _longjmp. Calling lua_error / luaL_error inside a C++ catch handler jumps out
// of the handler without __cxa_end_catch, so the exception is leaked and stays on libc++abi's caught-exceptions
// stack (it showed up in #17's abort message). Borrowed code that did that now pushes the error value inside the
// handler and raises it with lua_error only after the handler has finished.
#pragma once

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

// Pushes what luaL_error(L, "%s", message) would raise (the caller's position, then the message), without raising.
inline void h2_push_lua_error(lua_State* L, const char* message)
{
	luaL_where(L, 1);
	lua_pushstring(L, message);
	lua_concat(L, 2);
}
