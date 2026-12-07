// Hell2Pomegranate: crash reports for a Lua panic (#81). Hell2Modding makes its exception handler write a stack trace
// and a dump when Lua panics (Hell2Modding src/hades2/hades_lua.hpp:65-81). Here the panic writes a crash report with
// the Lua traceback. A panic is not in a signal handler, so luaL_traceback is safe to call.
#pragma once

#include "crash_report.h"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

#include <string>

// L can be NULL when only the message is known.
inline void h2_crash_report_lua_panic(lua_State* L, const char* message)
{
	std::string traceback;
	if (L && lua_checkstack(L, 4))
	{
		luaL_traceback(L, L, nullptr, 0);
		if (const char* text = lua_tostring(L, -1))
		{
			traceback = text;
		}
		lua_pop(L, 1);
	}
	h2_crash_report_event("Lua panic", message ? message : "(no message)", traceback.empty() ? nullptr : traceback.c_str());
}
