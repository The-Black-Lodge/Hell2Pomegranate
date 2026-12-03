#include "mod_state.h"

#include "overlay.h" // logf_

#include <stdio.h>
#include <string.h>

static int mods_ok(const char *mods)
{
	return mods && (!strcmp(mods, "unknown") || !strcmp(mods, "on") || !strcmp(mods, "off") || !strcmp(mods, "failed"));
}

int h2_format_mod_state(char *buf, size_t buf_size, pid_t pid, time_t start_unix, const char *version, const char *mods)
{
	if (!buf || buf_size < 32 || !version || !mods_ok(mods))
	{
		return -1;
	}
	// Version is SemVer from version.h; reject spaces so the line stays easy to split.
	if (strchr(version, ' ') || strchr(version, '\n') || strchr(version, '\r'))
	{
		return -1;
	}
	const int n = snprintf(buf, buf_size, "hell2pomegranate-state pid=%d start_unix=%lld version=%s mods=%s", (int)pid,
	                       (long long)start_unix, version, mods);
	if (n < 0 || (size_t)n >= buf_size)
	{
		return -1;
	}
	return 0;
}

void h2_log_mod_state(pid_t pid, time_t start_unix, const char *version, const char *mods)
{
	char line[256];
	if (h2_format_mod_state(line, sizeof line, pid, start_unix, version, mods) == 0)
	{
		logf_("%s", line);
	}
}
