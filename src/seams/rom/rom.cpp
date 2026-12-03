// Hell2Pomegranate platform seam for ReturnOfModdingBase src/rom/rom.cpp @ 693360501a.
//
// Upstream decides from the rom_enabled environment variable or command-line argument (rom.cpp:59-150) and
// numbers concurrent game instances with named mutexes (rom.cpp:183-185). On macOS: the same environment
// variable and argument, read with getenv/_NSGetArgv, and instance numbers from flock()ed lock files.
#include "rom/rom.hpp"

#include <crt_externs.h>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <string>
#include <sys/file.h>
#include <unistd.h>

namespace rom
{
	static bool is_false(const char* v)
	{
		return v && (!strcasecmp(v, "false") || !strcmp(v, "0"));
	}

	bool is_rom_enabled()
	{
		if (g_enabled_reason != enabled_reason::NOT_INIT)
		{
			return g_enabled_reason != enabled_reason::DISABLED_BY_ENV_VAR && g_enabled_reason != enabled_reason::DISABLED_BY_CMD_LINE;
		}

		g_enabled_reason = enabled_reason::ENABLED_BY_DEFAULT;
		if (const char* env = std::getenv("rom_enabled"))
		{
			g_enabled_reason = is_false(env) ? enabled_reason::DISABLED_BY_ENV_VAR : enabled_reason::ENABLED_BY_ENV_VAR;
		}

		// Arguments: "--rom_enabled false" or "--rom_enabled=false" (any leading dashes).
		int argc    = *_NSGetArgc();
		char** argv = *_NSGetArgv();
		for (int i = 1; i < argc; i++)
		{
			const char* a = argv[i];
			while (*a == '-')
			{
				a++;
			}
			if (strncmp(a, "rom_enabled", 11) != 0)
			{
				continue;
			}
			const char* v = a[11] == '=' ? a + 12 : (i + 1 < argc ? argv[i + 1] : nullptr);
			g_enabled_reason = is_false(v) ? enabled_reason::DISABLED_BY_CMD_LINE : enabled_reason::ENABLED_BY_CMD_LINE;
		}

		g_first_enabled_reason = g_enabled_reason;
		return g_enabled_reason != enabled_reason::DISABLED_BY_ENV_VAR && g_enabled_reason != enabled_reason::DISABLED_BY_CMD_LINE;
	}

	int32_t get_instance_id()
	{
		static int32_t id = []
		{
			const char* home = std::getenv("HOME");
			for (int32_t i = 0; i < 64; i++)
			{
				auto path = std::format("{}/Library/Caches/hell2pomegranate-instance{}.lock", home ? home : "/tmp", i);
				int fd    = open(path.c_str(), O_CREAT | O_RDWR, 0644);
				if (fd < 0)
				{
					continue;
				}
				if (flock(fd, LOCK_EX | LOCK_NB) == 0)
				{
					return i; // fd stays open (and locked) for the life of the process
				}
				close(fd);
			}
			return 0;
		}();
		return id;
	}

	std::string& get_instance_id_string()
	{
		static std::string s = get_instance_id() ? std::to_string(get_instance_id()) : std::string{};
		return s;
	}
} // namespace rom
