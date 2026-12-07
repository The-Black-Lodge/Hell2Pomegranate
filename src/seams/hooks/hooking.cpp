// hell2pomegranate-owned hooking seam: see the header.
#include "hooks/hooking.hpp"

#include "logger/logger.hpp"
#include "mod_state.h"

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

	bool h2_install_replacement(const std::string& name, void* target, void* detour, void** original)
	{
		*original = nullptr;
		if (!target)
		{
			LOG(ERROR) << "Hook " << name << ": no target address";
			h2_note_required_hook(name.c_str(), 0);
			return false;
		}
		std::scoped_lock lock(g_chains_mutex);
		gum_init_embedded();
		GumInterceptor* interceptor = gum_interceptor_obtain();

		const auto existing = g_chains.find(target);
		void* previous_top  = nullptr;
		void** previous_holder = nullptr;
		if (existing != g_chains.end())
		{
			// Re-point the target at the new detour; the oldest detour now calls the fresh trampoline to the game function.
			previous_top    = existing->second.top_detour;
			previous_holder = existing->second.trampoline_holder;
			gum_interceptor_revert(interceptor, target);
		}

		gpointer trampoline = nullptr;
		const auto rc       = gum_interceptor_replace(interceptor, target, detour, &trampoline, nullptr);
		if (rc != GUM_REPLACE_OK)
		{
			LOG(ERROR) << "Hook " << name << " at " << target << " failed (frida-gum " << (int)rc << ")";
			if (previous_top)
			{
				gpointer restored = nullptr;
				const auto back   = gum_interceptor_replace(interceptor, target, previous_top, &restored, nullptr);
				if (back == GUM_REPLACE_OK && previous_holder)
				{
					*previous_holder = restored;
					LOG(ERROR) << "Hook " << name << ": put the previous detour back";
				}
				else
				{
					LOG(ERROR) << "Hook " << name << ": could not put the previous detour back";
					g_chains.erase(target);
				}
			}
			g_object_unref(interceptor);
			h2_note_required_hook(name.c_str(), 0);
			return false;
		}
		g_object_unref(interceptor);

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
		h2_note_required_hook(name.c_str(), 1);
		return true;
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
