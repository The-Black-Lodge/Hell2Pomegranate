#include "mod_state.h"

#include "overlay.h" // logf_

#include <stdio.h>
#include <string.h>

static int mods_ok(const char *mods)
{
	return mods && (!strcmp(mods, "unknown") || !strcmp(mods, "on") || !strcmp(mods, "off") || !strcmp(mods, "failed"));
}

static int hook_ok(const char *hook)
{
	if (!hook || !hook[0]) return 0;
	for (const char *p = hook; *p; p++)
	{
		const unsigned char c = (unsigned char)*p;
		if (c <= 32 || c == 127) return 0;
	}
	return 1;
}

int h2_format_mod_state(char *buf, size_t buf_size, pid_t pid, time_t start_unix, const char *version, const char *mods,
                        const char *hook, const char *reason)
{
	if (!buf || buf_size < 32 || !version || !mods_ok(mods))
	{
		return -1;
	}
	if (hook && (!hook_ok(hook) || strcmp(mods, "failed") != 0))
	{
		return -1;
	}
	if (reason && (!hook_ok(reason) || strcmp(mods, "off") != 0))
	{
		return -1;
	}
	// Version is SemVer from version.h; reject spaces so the line stays easy to split.
	if (strchr(version, ' ') || strchr(version, '\n') || strchr(version, '\r'))
	{
		return -1;
	}
	char extra[96] = "";
	if (hook)
	{
		snprintf(extra, sizeof extra, " hook=%s", hook);
	}
	else if (reason)
	{
		snprintf(extra, sizeof extra, " reason=%s", reason);
	}
	const int n = snprintf(buf, buf_size, "hell2pomegranate-state pid=%d start_unix=%lld version=%s mods=%s%s", (int)pid,
	                       (long long)start_unix, version, mods, extra);
	if (n < 0 || (size_t)n >= buf_size)
	{
		return -1;
	}
	return 0;
}

void h2_log_mod_state(pid_t pid, time_t start_unix, const char *version, const char *mods, const char *hook, const char *reason)
{
	char line[256];
	if (h2_format_mod_state(line, sizeof line, pid, start_unix, version, mods, hook, reason) == 0)
	{
		logf_("%s", line);
	}
}

const char *h2_required_hook_name(const char *install_name)
{
	if (!install_name) return NULL;
	if (!strcmp(install_name, "ScriptManager_Load") || !strcmp(install_name, "sgg::ScriptManager::Load")
	    || !strcmp(install_name, "ScriptManager::Load"))
	{
		return "ScriptManager::Load";
	}
	if (!strcmp(install_name, "lua_pcallk")) return "lua_pcallk";
	if (!strcmp(install_name, "luaL_loadbufferx")) return "luaL_loadbufferx";
	if (!strcmp(install_name, "sgg::ScriptManager::InitLua") || !strcmp(install_name, "InitLua")) return "InitLua";
	if (!strcmp(install_name, "sgg::World::Update") || !strcmp(install_name, "World::Update")) return "World::Update";
	return NULL;
}

static char g_failed_hook[64];

void h2_note_required_hook(const char *install_name, int ok)
{
	const char *name = h2_required_hook_name(install_name);
	if (!name || ok || g_failed_hook[0]) return;
	snprintf(g_failed_hook, sizeof g_failed_hook, "%s", name);
}

const char *h2_failed_required_hook(void)
{
	return g_failed_hook[0] ? g_failed_hook : NULL;
}
