// Hell2Pomegranate: the Lua thread check (#101). See lua_thread_check.hpp.
#include "hell2pomegranate/lua_thread_check.hpp"

#include "hades2/pdb_symbol_map.hpp"
#include "hooks/hooking.hpp"
#include "logger/logger.hpp"

#include <dlfcn.h>
#include <execinfo.h>
#include <filesystem>
#include <pthread.h>

namespace h2_lua_thread_check
{
	namespace
	{
		bool g_enabled = false;
		thread_table g_table;

		// A count for each call is too slow under a lock, so each thread counts locally and adds its count to the
		// table in steps of k_flush calls.
		constexpr std::uint64_t k_flush = 4096;
		thread_local std::uint64_t t_pending[function_count] = {};
		thread_local bool t_seen[function_count]             = {};

		std::uint64_t current_thread_id()
		{
			std::uint64_t id = 0;
			pthread_threadid_np(nullptr, &id);
			return id;
		}

		void log_first_call(function which, std::uint64_t thread_id, bool is_main)
		{
			char name[64] = {};
			pthread_getname_np(pthread_self(), name, sizeof(name));
			LOGF(WARNING,
			     "Lua thread check: first {} call on thread {} ({}, name \"{}\").",
			     function_name(which),
			     thread_id,
			     is_main ? "main" : "not main",
			     name);
			if (is_main)
			{
				return;
			}
			void* frames[12];
			const int count = backtrace(frames, 12);
			for (int i = 1; i < count; ++i)
			{
				Dl_info info{};
				if (dladdr(frames[i], &info) && info.dli_sname)
				{
					LOGF(WARNING,
					     "Lua thread check:   #{} {} + {:#x}",
					     i,
					     info.dli_sname,
					     reinterpret_cast<std::uintptr_t>(frames[i]) - reinterpret_cast<std::uintptr_t>(info.dli_saddr));
				}
				else
				{
					LOGF(WARNING, "Lua thread check:   #{} {}", i, frames[i]);
				}
			}
		}

		void note_call(function which)
		{
			if (!t_seen[which])
			{
				t_seen[which]        = true;
				const auto thread_id = current_thread_id();
				const bool is_main   = pthread_main_np() != 0;
				g_table.record(which, thread_id, is_main);
				log_first_call(which, thread_id, is_main);
				return;
			}
			if (++t_pending[which] >= k_flush)
			{
				g_table.record(which, current_thread_id(), pthread_main_np() != 0, t_pending[which]);
				t_pending[which] = 0;
			}
		}

		void hook_luaV_execute(void* L)
		{
			note_call(lua_execute);
			big::g_hooking->get_original<hook_luaV_execute>()(L);
		}

		void* hook_l_malloc(void* ud, void* ptr, std::size_t osize, std::size_t nsize)
		{
			note_call(lua_alloc);
			return big::g_hooking->get_original<hook_l_malloc>()(ud, ptr, osize, nsize);
		}
	} // namespace

	void init(const std::string& base_dir)
	{
		std::error_code ec;
		const auto marker = std::filesystem::path(base_dir) / k_marker_name;
		if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(marker, ec)))
		{
			return;
		}
		// The symbols, checked in build 1.143476: luaV_execute(lua_State*) at 0x100020f08 (global) and the local
		// l_malloc(void*, void*, unsigned long, unsigned long) at 0x10035073c.
		auto& map          = big::hades2_symbol_to_address;
		const auto execute = map.find_mangled("_Z12luaV_executeP9lua_State");
		const auto alloc   = map.find_mangled("_ZL8l_mallocPvS_mm");
		LOGF(WARNING,
		     "Lua thread check: on (marker file {}). luaV_execute at {}, l_malloc at {}.",
		     marker.string(),
		     (void*)execute,
		     (void*)alloc);
		if (execute)
		{
			big::hooking::detour_hook_helper::add_queue<hook_luaV_execute>("luaV_execute (Lua thread check)", execute);
		}
		if (alloc)
		{
			big::hooking::detour_hook_helper::add_queue<hook_l_malloc>("l_malloc (Lua thread check)", alloc);
		}
		g_enabled = execute || alloc;
	}

	void report()
	{
		if (!g_enabled)
		{
			return;
		}
		for (const auto& line : summary_lines(g_table.entries()))
		{
			LOGF(WARNING, "{}", line);
		}
		Logger::FlushQueue();
	}
} // namespace h2_lua_thread_check
