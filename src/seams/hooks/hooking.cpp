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
		// Several detours can replace one game function (fsAppendPathComponent has three: plugin files, rom.data and
		// rom.audio). frida-gum takes one replacement per address, so they form a chain: the newest detour is installed,
		// each detour's original is the detour installed before it, and the oldest one's original is frida's trampoline
		// to the game function.
		struct chain
		{
			void* top_detour;           // the detour frida calls
			void** trampoline_holder;   // the oldest detour's original: the only one that holds the trampoline
		};
		std::unordered_map<void*, chain> g_chains;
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
			// Re-point the target at the new detour; the oldest detour now calls the fresh trampoline to the game function.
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
			*existing->second.trampoline_holder = trampoline;
			*original                           = existing->second.top_detour;
			existing->second.top_detour         = detour;
			LOG(DEBUG) << "Hooked " << name << " at " << target << " (chained in front of an existing detour)";
		}
		else
		{
			*original        = trampoline;
			g_chains[target] = {detour, original};
			LOG(DEBUG) << "Hooked " << name << " at " << target;
		}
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
