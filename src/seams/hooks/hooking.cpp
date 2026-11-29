// h2macos platform seam for ReturnOfModdingBase src/hooks/hooking.cpp @ 693360501a: see the header.
#include "hooks/hooking.hpp"

#include "logger/logger.hpp"

extern "C"
{
#include "frida-gum.h"
}

namespace big
{
	void* h2_install_replacement(const std::string& name, void* target, void* detour)
	{
		if (!target)
		{
			LOG(ERROR) << "Hook " << name << ": no target address";
			return nullptr;
		}
		gum_init_embedded();
		GumInterceptor* interceptor = gum_interceptor_obtain();
		gpointer original           = nullptr;
		const auto rc               = gum_interceptor_replace(interceptor, target, detour, &original, nullptr);
		g_object_unref(interceptor);
		if (rc != GUM_REPLACE_OK)
		{
			LOG(ERROR) << "Hook " << name << " at " << target << " failed (frida-gum " << (int)rc << ")";
			return nullptr;
		}
		LOG(DEBUG) << "Hooked " << name << " at " << target;
		return original;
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
