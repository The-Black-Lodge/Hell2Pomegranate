// Hell2Pomegranate platform seam for ReturnOfModdingBase src/lua/bindings/memory.cpp @ 693360501a.
//
// Upstream's rom.memory is x86-64 code generation and patching (asmjit, PolyHook2). On macOS (ADR 0003, amended for
// #22) it is partly supported:
// - scan_pattern / scan_pattern_from_module consult the known-pattern table (memory_known_patterns.hpp): a known
//   Windows pattern returns the same function in the Mac binary; anything else returns a null pointer, as upstream
//   does when a pattern doesn't match (memory.cpp:151-176), so mods take their own fallback.
// - pointer has upstream's methods (memory.cpp:56-110, memory.hpp) except rip/rip_cmp (x86 instruction decoding)
//   and patch_* (they need upstream's lua_patch), which raise.
// - dynamic_hook works for functions whose parameters and return value are integers, pointers, bools or C strings
//   (at most 8 parameters): a frida-gum replacement whose generic arm64 thunk passes x0-x7 through
//   (upstream: an asmjit-generated detour). Pre/post callbacks and value_wrapper behave as upstream
//   (memory.cpp:212-300). float/double signatures raise.
// - dynamic_hook_mid works only where the known-pattern table holds a hand-written Mac equivalent for that exact
//   site and that exact callback (mod file and lines); the callback is not called, the equivalent stands in for it.
//   Anything else raises the reason.
// - Everything else (patch, allocate, free, dynamic_call, get_module_base_address, ...) raises an error naming itself.
// get_usertype_pointer and get_table_pointer only return an address, so they keep their upstream behaviour.
#include "lua/bindings/memory.hpp"

#include "logger/logger.hpp"
#include "lua/bindings/memory_known_patterns.hpp"
#include "lua/lua_manager.hpp"
#include "lua/lua_module.hpp"

#include <cstring>
#include <format>
#include <memory>
#include <mutex>
#include <unordered_map>

extern "C"
{
#include "frida-gum.h"
}

std::recursive_mutex& h2_lua_mutex(); // src/core/rom_glue.cpp: the Lua manager's mutex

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

	// Upstream's lua::memory::pointer (memory.hpp, memory.cpp:56-110), without rip/rip_cmp/patch.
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

		template<typename T>
		T get()
		{
			return *(T*)m_address;
		}

		template<typename T>
		void set(T value)
		{
			*(T*)m_address = value;
		}

		std::string get_string()
		{
			return std::string((char*)m_address);
		}

		void set_string(const std::string& string, int max_length)
		{
			strncpy((char*)m_address, string.data(), max_length);
		}

		bool is_null()
		{
			return m_address == 0;
		}

		bool is_valid()
		{
			return !is_null();
		}

		pointer deref()
		{
			return pointer(*(uintptr_t*)m_address);
		}

		uintptr_t get_address() const
		{
			return m_address;
		}
	};

	static pointer scan_pattern_from_module(const std::string&, const std::string& pattern)
	{
		return pointer(known_patterns::find(pattern));
	}

	static pointer scan_pattern(const std::string& pattern)
	{
		return pointer(known_patterns::find(pattern));
	}

	// ---- dynamic_hook -------------------------------------------------------------------------------------------

	// The value kinds upstream's value_wrapper_t distinguishes (memory.cpp:212-260), plus the integer width and sign
	// needed to read an arm64 register slot (upstream reads every integer as int64 from its own frame).
	struct value_type
	{
		enum kind_t
		{
			void_,
			boolean_,
			string_,
			integer_,
		} kind = integer_;
		int bits         = 64;
		bool is_unsigned = false;
	};

	static bool parse_type(std::string name, value_type& out)
	{
		while (!name.empty() && name.back() == ' ')
		{
			name.pop_back();
		}
		if (name == "void")
		{
			out.kind = value_type::void_;
			return true;
		}
		if (name == "float" || name == "double")
		{
			return false;
		}
		if (name == "bool")
		{
			out.kind = value_type::boolean_;
			return true;
		}
		if (name == "const char*" || name == "char*")
		{
			out.kind = value_type::string_;
			return true;
		}
		out.kind = value_type::integer_;
		if (name.ends_with('*'))
		{
			out.bits        = 64;
			out.is_unsigned = true;
			return true;
		}
		out.is_unsigned = name.starts_with("u") || name.starts_with("unsigned");
		if (name.find("int8") != std::string::npos || name == "char" || name == "unsigned char" || name == "signed char")
		{
			out.bits = 8;
		}
		else if (name.find("int16") != std::string::npos || name.find("short") != std::string::npos)
		{
			out.bits = 16;
		}
		else if (name.find("int32") != std::string::npos || name == "int" || name == "unsigned int" || name == "unsigned")
		{
			out.bits = 32;
		}
		else
		{
			out.bits = 64; // int64_t, uint64_t, size_t, uintptr_t, long, long long, ...
		}
		return true;
	}

	// A register slot read and written with the declared type (upstream value_wrapper_t).
	struct value_wrapper
	{
		uint64_t* m_slot;
		value_type m_type;

		sol::object get(sol::this_state state)
		{
			const uint64_t raw = *m_slot;
			switch (m_type.kind)
			{
			case value_type::boolean_: return sol::make_object(state, (raw & 0xff) != 0);
			case value_type::string_: return raw ? sol::make_object(state, (const char*)raw) : sol::make_object(state, sol::lua_nil);
			case value_type::integer_:
			{
				if (m_type.bits == 64)
				{
					return m_type.is_unsigned ? sol::make_object(state, (lua_Number)raw) : sol::make_object(state, (lua_Number)(int64_t)raw);
				}
				const uint64_t mask  = (1ull << m_type.bits) - 1;
				const uint64_t value = raw & mask;
				if (!m_type.is_unsigned && (value >> (m_type.bits - 1)))
				{
					return sol::make_object(state, (lua_Number)(int64_t)(value | ~mask));
				}
				return sol::make_object(state, (lua_Number)value);
			}
			default: return sol::make_object(state, sol::lua_nil);
			}
		}

		void set(sol::object new_val, sol::this_state)
		{
			if (m_type.kind == value_type::boolean_ && new_val.is<bool>())
			{
				*m_slot = new_val.as<bool>() ? 1 : 0;
			}
			else if (m_type.kind == value_type::string_ && new_val.is<const char*>())
			{
				*m_slot = (uint64_t)new_val.as<const char*>(); // as upstream: the Lua string must outlive the call
			}
			else if (m_type.kind == value_type::integer_ && new_val.is<lua_Number>())
			{
				*m_slot = (uint64_t)(int64_t)new_val.as<lua_Number>();
			}
		}
	};

	struct dynamic_hook_t
	{
		std::string name;
		uintptr_t target = 0;
		value_type return_type;
		std::vector<value_type> param_types;
		void* original = nullptr;
		// Keyed by mod GUID, so a mod that registers again (reload) replaces its callbacks instead of adding more.
		std::vector<std::pair<std::string, sol::protected_function>> pre;
		std::vector<std::pair<std::string, sol::protected_function>> post;
	};

	static std::mutex g_dynamic_hooks_mutex;
	// Never destroyed: the hooks stay installed until the process ends, and the callbacks are released earlier, while
	// their Lua state is still alive (release_dynamic_hook_callbacks).
	static auto& g_dynamic_hooks = *new std::unordered_map<uintptr_t, std::unique_ptr<dynamic_hook_t>>();

	using generic_fn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

	// Calls each callback with (return_value, arg1, ...) as value_wrappers. Returns false if a pre callback returned
	// false (upstream: skip the original function).
	static bool run_callbacks(dynamic_hook_t& hook, std::vector<std::pair<std::string, sol::protected_function>>& callbacks, uint64_t* ret, uint64_t* args, bool is_pre)
	{
		bool call_original = true;
		for (auto& [guid, f] : callbacks)
		{
			std::vector<value_wrapper> wrappers;
			wrappers.reserve(hook.param_types.size() + 1);
			wrappers.push_back({ret, hook.return_type});
			for (size_t i = 0; i < hook.param_types.size(); i++)
			{
				wrappers.push_back({&args[i], hook.param_types[i]});
			}
			sol::protected_function_result result = f(sol::as_args(wrappers));
			if (!result.valid())
			{
				sol::error err = result;
				LOG(ERROR) << "rom.memory.dynamic_hook '" << hook.name << "' (" << guid << "): " << err.what();
				continue;
			}
			if (is_pre && result.get_type() == sol::type::boolean && !result.get<bool>())
			{
				call_original = false;
			}
		}
		return call_original;
	}

	// The replacement for every dynamic_hook target. On arm64 the integer/pointer arguments are x0-x7 and the result
	// is x0, so one signature fits every supported hook; unused registers pass through untouched.
	static uint64_t dynamic_hook_thunk(uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7)
	{
		GumInvocationContext* ic = gum_interceptor_get_current_invocation();
		dynamic_hook_t* hook     = nullptr;
		{
			std::scoped_lock lock(g_dynamic_hooks_mutex);
			const auto it = g_dynamic_hooks.find((uintptr_t)ic->function);
			if (it != g_dynamic_hooks.end())
			{
				hook = it->second.get();
			}
		}
		if (!hook || !hook->original)
		{
			return 0; // can't happen: the thunk is only installed with its hook registered
		}

		uint64_t args[8] = {a0, a1, a2, a3, a4, a5, a6, a7};
		uint64_t ret     = 0;
		bool call_original = true;
		const bool have_lua = big::g_lua_manager != nullptr;
		if (have_lua && !hook->pre.empty())
		{
			std::scoped_lock lock(h2_lua_mutex()); // release_dynamic_hook_callbacks takes it too
			call_original = run_callbacks(*hook, hook->pre, &ret, args, true);
		}
		if (call_original)
		{
			ret = ((generic_fn)hook->original)(args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7]);
		}
		if (have_lua && !hook->post.empty())
		{
			std::scoped_lock lock(h2_lua_mutex());
			run_callbacks(*hook, hook->post, &ret, args, false);
		}
		return ret;
	}

	void release_dynamic_hook_callbacks()
	{
		std::scoped_lock lua_lock(h2_lua_mutex());
		std::scoped_lock lock(g_dynamic_hooks_mutex);
		size_t released = 0;
		for (auto& [target, hook] : g_dynamic_hooks)
		{
			released += hook->pre.size() + hook->post.size();
			hook->pre.clear();
			hook->post.clear();
		}
		if (released)
		{
			LOG(INFO) << "rom.memory: released " << released << " dynamic_hook callback(s): the game's Lua state is closing";
		}
	}

	static void add_callback(std::vector<std::pair<std::string, sol::protected_function>>& list, const std::string& guid, sol::protected_function f)
	{
		for (auto& entry : list)
		{
			if (entry.first == guid)
			{
				entry.second = std::move(f);
				return;
			}
		}
		list.emplace_back(guid, std::move(f));
	}

	static uintptr_t dynamic_hook_table_overload(const std::string& hook_name, const std::string& return_type, sol::table param_types_table, pointer& target_func_ptr_obj, sol::table callbacks, sol::this_environment env_, sol::this_state L)
	{
		if (!target_func_ptr_obj.is_valid())
		{
			LOG(ERROR) << "Invalid target func ptr obj.";
			return 0;
		}

		big::lua_module* module = big::lua_module::this_from(env_);
		if (!module)
		{
			return 0;
		}

		value_type ret_type;
		if (!parse_type(return_type, ret_type))
		{
			luaL_error(L, "rom.memory.dynamic_hook '%s': return type '%s' is not supported on macOS yet", hook_name.c_str(), return_type.c_str());
			return 0;
		}
		std::vector<value_type> params;
		for (const auto& [k, v] : param_types_table)
		{
			if (!v.is<const char*>())
			{
				continue;
			}
			value_type t;
			const std::string name = v.as<const char*>();
			if (!parse_type(name, t) || t.kind == value_type::void_)
			{
				luaL_error(L, "rom.memory.dynamic_hook '%s': parameter type '%s' is not supported on macOS yet", hook_name.c_str(), name.c_str());
				return 0;
			}
			params.push_back(t);
		}
		if (params.size() > 8)
		{
			luaL_error(L, "rom.memory.dynamic_hook '%s': more than 8 parameters is not supported on macOS", hook_name.c_str());
			return 0;
		}

		sol::optional<sol::protected_function> pre_lua_callback  = callbacks[1];
		sol::optional<sol::protected_function> post_lua_callback = callbacks[2];
		if (!pre_lua_callback && !post_lua_callback)
		{
			return 0;
		}

		const auto target = target_func_ptr_obj.get_address();
		std::scoped_lock lock(g_dynamic_hooks_mutex);
		auto& slot = g_dynamic_hooks[target];
		if (!slot)
		{
			auto hook         = std::make_unique<dynamic_hook_t>();
			hook->name        = hook_name;
			hook->target      = target;
			hook->return_type = ret_type;
			hook->param_types = params;

			gum_init_embedded();
			GumInterceptor* interceptor = gum_interceptor_obtain();
			gum_interceptor_begin_transaction(interceptor);
			const auto rc = gum_interceptor_replace(interceptor, (gpointer)target, (gpointer)&dynamic_hook_thunk, (gpointer*)&hook->original, nullptr);
			gum_interceptor_end_transaction(interceptor);
			if (rc != GUM_REPLACE_OK)
			{
				g_dynamic_hooks.erase(target);
				LOG(ERROR) << "rom.memory.dynamic_hook '" << hook_name << "': could not hook " << (void*)target << " (" << (int)rc << ")";
				return 0;
			}
			LOG(INFO) << "rom.memory.dynamic_hook '" << hook_name << "' installed at " << (void*)target;
			slot = std::move(hook);
		}
		if (pre_lua_callback)
		{
			add_callback(slot->pre, module->guid(), pre_lua_callback.value());
		}
		if (post_lua_callback)
		{
			add_callback(slot->post, module->guid(), post_lua_callback.value());
		}
		return target;
	}

	static uintptr_t dynamic_hook(const std::string& hook_name, const std::string& return_type, sol::table param_types_table, pointer& target_func_ptr_obj, sol::protected_function pre_lua_callback, sol::protected_function post_lua_callback, sol::this_environment env_, sol::this_state L)
	{
		sol::table callbacks(L, sol::create);
		callbacks[1] = pre_lua_callback;
		callbacks[2] = post_lua_callback;
		return dynamic_hook_table_overload(hook_name, return_type, param_types_table, target_func_ptr_obj, callbacks, env_, L);
	}

	// Upstream signature (memory.cpp): (hook_name, param_captures_types, param_captures, stack_restore_offset,
	// target_func_ptr, mid_callback).
	static uintptr_t dynamic_hook_mid(const std::string& hook_name, sol::object, sol::object, sol::object, pointer& target_func_ptr_obj, sol::object callback, sol::this_state L)
	{
		const auto target = target_func_ptr_obj.get_address();
		{
			known_patterns::mid_hook_caller caller;
			if (callback.get_type() == sol::type::function)
			{
				lua_Debug info{};
				callback.push(L);
				// A function from a file has a source like "@/path/to/file.lua". This removes it from the stack.
				if (lua_getinfo(L, ">S", &info) && info.source && info.source[0] == '@')
				{
					caller = {info.source + 1, info.linedefined, info.lastlinedefined};
				}
			}
			const auto result = known_patterns::apply_mid_hook(hook_name, target, caller);
			if (result.applied)
			{
				return target;
			}
			// Lua keeps its own copy, so these strings are freed before the error leaves this function.
			lua_pushfstring(L, "rom.memory.dynamic_hook_mid '%s': %s", hook_name.c_str(), result.error.c_str());
		}
		lua_error(L);
		return 0;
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

		for (const char* name : {"patch", "get_module_base_address", "allocate", "free", "dynamic_hook_enable", "dynamic_hook_disable", "dynamic_call", "resolve_pointer_to_type"})
		{
			add_unsupported(ns, name);
		}

		auto pointer_ut            = ns.new_usertype<pointer>("pointer", sol::constructors<pointer(uintptr_t)>());
		pointer_ut["add"]          = &pointer::add;
		pointer_ut["sub"]          = &pointer::sub;
		pointer_ut["get_byte"]     = &pointer::get<uint8_t>;
		pointer_ut["get_word"]     = &pointer::get<uint16_t>;
		pointer_ut["get_dword"]    = &pointer::get<uint32_t>;
		pointer_ut["get_qword"]    = &pointer::get<uint64_t>;
		pointer_ut["get_float"]    = &pointer::get<float>;
		pointer_ut["get_double"]   = &pointer::get<double>;
		pointer_ut["get_string"]   = &pointer::get_string;
		pointer_ut["set_byte"]     = &pointer::set<uint8_t>;
		pointer_ut["set_word"]     = &pointer::set<uint16_t>;
		pointer_ut["set_dword"]    = &pointer::set<uint32_t>;
		pointer_ut["set_qword"]    = &pointer::set<uint64_t>;
		pointer_ut["set_float"]    = &pointer::set<float>;
		pointer_ut["set_double"]   = &pointer::set<double>;
		pointer_ut["set_string"]   = &pointer::set_string;
		pointer_ut["is_null"]      = &pointer::is_null;
		pointer_ut["is_valid"]     = &pointer::is_valid;
		pointer_ut["deref"]        = &pointer::deref;
		pointer_ut["get_address"]  = &pointer::get_address;
		for (const char* name : {"rip", "rip_cmp", "patch_byte", "patch_word", "patch_dword", "patch_qword", "patch_float", "patch_double"})
		{
			const std::string full = std::format("rom.memory.pointer:{}", name);
			pointer_ut[name]       = [full](sol::this_state L, sol::variadic_args) -> int
			{
				return luaL_error(L, "%s is not supported on macOS (x86-only)", full.c_str());
			};
		}

		auto value_wrapper_ut   = ns.new_usertype<value_wrapper>("value_wrapper", sol::no_constructor);
		value_wrapper_ut["get"] = &value_wrapper::get;
		value_wrapper_ut["set"] = &value_wrapper::set;

		ns["scan_pattern_from_module"] = scan_pattern_from_module;
		ns["scan_pattern"]             = scan_pattern;
		ns["dynamic_hook"]             = sol::overload(dynamic_hook, dynamic_hook_table_overload);
		ns["dynamic_hook_mid"]         = dynamic_hook_mid;

		ns["get_usertype_pointer"] = &rom_lua_bind_get_usertype_pointer;
		ns["get_table_pointer"]    = &rom_lua_bind_get_table_pointer;
	}
} // namespace lua::memory
