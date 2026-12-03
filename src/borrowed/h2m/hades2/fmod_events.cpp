// Hell2Pomegranate: borrowed from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE), lines 1747-1766 and
// 1786-1794: the FMOD::Studio::System::getEvent hook. Mods (Zagreus Journey's Hades 1 music) name events by GUID,
// "{4c02268d-...}"; the game prefixes "event:", and FMOD accepts "{guid}" or "event:/path" but not "event:{guid}", so
// the event isn't found and nothing plays. The hook strips the "event:" prefix in front of a GUID.
// Divergences are marked "Hell2Pomegranate:".
#include "logger/logger.hpp"

#include <hooks/hooking.hpp>

#include <cstring>
#include <dlfcn.h>

// Hell2Pomegranate: FMOD_RESULT is an int; upstream declares __int64 (the result is in eax/w0 either way).
static int hook_fmodstudio_getevent(void* fmodstudio_event_system_this, const char* event_name, void** event_description_result)
{
	if (event_name && strstr(event_name, "event:{") && strstr(event_name, "}"))
	{
		event_name = &event_name[6];
	}

	const auto res = big::g_hooking->get_original<hook_fmodstudio_getevent>()(fmodstudio_event_system_this, event_name, event_description_result);
	if (res != 0)
	{
		LOG(WARNING) << "Failed playing " << (event_name ? event_name : "(null)") << " - " << res;
	}

	return res;
}

// Hell2Pomegranate: upstream rewrites the game's import table entry for fmodstudio.dll; on Mac the game links
// libfmodstudio.dylib, so the exported function itself is hooked.
void h2_init_fmod_event_hook()
{
	if (void* get_event = dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio6System8getEventEPKcPPNS0_16EventDescriptionE"))
	{
		static auto hook_ = big::hooking::detour_hook_helper::add_queue<hook_fmodstudio_getevent>("FMOD::Studio::System::getEvent", get_event);
	}
	else
	{
		LOG(ERROR) << "FMOD::Studio::System::getEvent not found; sounds mods name by GUID will not play";
	}
}
