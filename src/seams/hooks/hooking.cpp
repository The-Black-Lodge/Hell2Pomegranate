// h2macos platform seam for ReturnOfModdingBase src/hooks/hooking.cpp @ 693360501a: see the header.
#include "hooks/hooking.hpp"

#include "logger/logger.hpp"

#include <mutex>
#include <unordered_map>

extern "C"
{
#include "frida-gum.h"
}

namespace big
{
	namespace
	{
		struct chain_top
		{
			void* detour;
			void** original; // where the current top detour finds the function after it
		};
		std::unordered_map<void*, chain_top> g_chains;
		std::mutex g_chains_mutex;
	} // namespace

	void h2_install_replacement(const std::string& name, void* target, void* detour, void** original)
	{
		*original = nullptr;
		if (!target)
		{
			LOG(ERROR) << "Hook " << name << ": no target address";
			return;
		}
		std::scoped_lock lock(g_chains_mutex);
		gum_init_embedded();
		GumInterceptor* interceptor = gum_interceptor_obtain();

		const auto existing = g_chains.find(target);
		if (existing != g_chains.end())
		{
			// Re-point the target at the new detour; the old top now calls the fresh trampoline to the game function.
			gum_interceptor_revert(interceptor, target);
		}

		gpointer trampoline = nullptr;
		const auto rc       = gum_interceptor_replace(interceptor, target, detour, &trampoline, nullptr);
		g_object_unref(interceptor);
		if (rc != GUM_REPLACE_OK)
		{
			LOG(ERROR) << "Hook " << name << " at " << target << " failed (frida-gum " << (int)rc << ")";
			return;
		}

		if (existing != g_chains.end())
		{
			*existing->second.original = trampoline;
			*original                  = existing->second.detour;
			LOG(DEBUG) << "Hooked " << name << " at " << target << " (chained in front of an existing detour)";
		}
		else
		{
			*original = trampoline;
			LOG(DEBUG) << "Hooked " << name << " at " << target;
		}
		g_chains[target] = {detour, original};
	}

	hooking::hooking()
	{
		g_hooking = this;
	}

	hooking::~hooking()
	{
		g_hooking = nullptr;
	}

	void hooking::enable()
	{
		m_enabled                                    = true;
		detour_hook_helper::m_hooking_enabled = true;
		detour_hook_helper::execute_queue();
	}

	void hooking::disable()
	{
		// Hooks stay installed for the life of the process, as upstream's do once the game runs.
		m_enabled = false;
	}
} // namespace big
