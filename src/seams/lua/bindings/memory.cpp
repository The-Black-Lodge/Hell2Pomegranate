// h2macos platform seam for ReturnOfModdingBase src/lua/bindings/memory.cpp @ 693360501a.
//
// rom.memory stays present so mods see a table, but each x86-only function raises an error naming itself
// (Unsupported API, ADR 0003). The names are upstream's (memory.cpp:978-1009). get_usertype_pointer and
// get_table_pointer only return an address, which works anywhere, so they keep their upstream behaviour.
//
// Exception (#22): scan_pattern and scan_pattern_from_module find nothing and return a null pointer, as upstream does
// when a pattern doesn't match (memory.cpp:151-176). x86 byte patterns can never match the arm64 binary, and mods
// already handle a failed scan (e.g. zerp-WeaponFusion logs "Unable to patch" and carries on). The pointer type has
// upstream's address-only methods (memory.cpp:56-110); the ones that read, write or patch memory still raise.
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

	// Upstream's lua::memory::pointer (memory.hpp:11-250), address part only.
	struct pointer
	{
		uintptr_t m_address = 0;

		explicit pointer(uintptr_t address) :
		    m_address(address)
		{
		}

		pointer add(uintptr_t offset)
		{
			return pointer(m_address + offset);
		}

		pointer sub(uintptr_t offset)
		{
			return pointer(m_address - offset);
		}

		bool is_null()
		{
			return m_address == 0;
		}

		bool is_valid()
		{
			return !is_null();
		}

		uintptr_t get_address() const
		{
			return m_address;
		}
	};

	static pointer scan_pattern_from_module(const std::string&, const std::string&)
	{
		return pointer(0);
	}

	static pointer scan_pattern(const std::string&)
	{
		return pointer(0);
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

		for (const char* name : {"patch", "value_wrapper", "get_module_base_address", "allocate", "free", "dynamic_hook", "dynamic_hook_mid", "dynamic_hook_enable", "dynamic_hook_disable", "dynamic_call", "resolve_pointer_to_type"})
		{
			add_unsupported(ns, name);
		}

		auto pointer_ut           = ns.new_usertype<pointer>("pointer", sol::constructors<pointer(uintptr_t)>());
		pointer_ut["add"]         = &pointer::add;
		pointer_ut["sub"]         = &pointer::sub;
		pointer_ut["is_null"]     = &pointer::is_null;
		pointer_ut["is_valid"]    = &pointer::is_valid;
		pointer_ut["get_address"] = &pointer::get_address;
		for (const char* name : {"rip", "rip_cmp", "get_byte", "get_word", "get_dword", "get_qword", "get_float", "get_double", "get_string", "set_byte", "set_word", "set_dword", "set_qword", "set_float", "set_double", "set_string", "patch_byte", "patch_word", "patch_dword", "patch_qword", "patch_float", "patch_double", "deref"})
		{
			const std::string full = std::format("rom.memory.pointer:{}", name);
			pointer_ut[name]       = [full](sol::this_state L, sol::variadic_args) -> int
			{
				return luaL_error(L, "%s is not supported on macOS (x86-only)", full.c_str());
			};
		}

		ns["scan_pattern_from_module"] = scan_pattern_from_module;
		ns["scan_pattern"]             = scan_pattern;

		ns["get_usertype_pointer"] = &rom_lua_bind_get_usertype_pointer;
		ns["get_table_pointer"]    = &rom_lua_bind_get_table_pointer;
	}
} // namespace lua::memory
