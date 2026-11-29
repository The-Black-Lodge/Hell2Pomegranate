// h2macos platform seam for ReturnOfModdingBase src/lua/bindings/memory.cpp @ 693360501a.
//
// rom.memory stays present so mods see a table, but each x86-only function raises an error naming itself
// (Unsupported API, ADR 0003). The names are upstream's (memory.cpp:978-1009). get_usertype_pointer and
// get_table_pointer only return an address, which works anywhere, so they keep their upstream behaviour.
#include "lua/bindings/memory.hpp"

#include <format>

namespace lua::memory
{
	// Copied verbatim from upstream memory.cpp:19-50.
	int rom_lua_bind_get_usertype_pointer(lua_State* L)
	{
		// Check if the first argument is a userdata
		if (!lua_isuserdata(L, 1))
		{
			return luaL_error(L, "Expected a userdata.");
		}

		// Get the raw pointer to the userdata
		void* userdata = *(void**)lua_touserdata(L, 1);

		// Push the pointer as a Lua number
		lua_pushnumber(L, (lua_Number)(uintptr_t)userdata);

		// Return 1 value to Lua (the pointer)
		return 1;
	}

	int rom_lua_bind_get_table_pointer(lua_State* L)
	{
		// Check if the first argument is a table
		if (!lua_istable(L, 1))
		{
			return luaL_error(L, "Expected a table.");
		}
		// Get the internal pointer to the table (no dereference needed)
		const void* ptr = lua_topointer(L, 1);
		// Push the pointer as a Lua number
		lua_pushnumber(L, (lua_Number)(uintptr_t)ptr);
		// Return 1 value to Lua (the pointer)
		return 1;
	}

	static void add_unsupported(sol::table& ns, const char* name)
	{
		const std::string full = std::format("rom.memory.{}", name);
		ns.set_function(name,
		                [full](sol::this_state L, sol::variadic_args) -> int
		                {
			                return luaL_error(L, "%s is not supported on macOS (x86-only)", full.c_str());
		                });
	}

	void bind(sol::table& state)
	{
		auto ns = state.create_named("memory");

		for (const char* name : {"pointer", "patch", "value_wrapper", "get_module_base_address", "scan_pattern_from_module", "scan_pattern", "allocate", "free", "dynamic_hook", "dynamic_hook_mid", "dynamic_hook_enable", "dynamic_hook_disable", "dynamic_call", "resolve_pointer_to_type"})
		{
			add_unsupported(ns, name);
		}

		ns["get_usertype_pointer"] = &rom_lua_bind_get_usertype_pointer;
		ns["get_table_pointer"]    = &rom_lua_bind_get_table_pointer;
	}
} // namespace lua::memory
