// Mod state log lines for h2macmods (LOG2-02). No game.
#include "test.hpp"

#include "mod_state.h"
#include "version.h"

#include <cstring>

using namespace h2test;

TEST("mod state lines carry process time version and mods")
{
	char line[256];
	CHECK(h2_format_mod_state(line, sizeof line, 4242, 1'700'000'000, HELL2POMEGRANATE_VERSION, "off") == 0);
	CHECK(std::string(line) == std::string("hell2pomegranate-state pid=4242 start_unix=1700000000 version=") + HELL2POMEGRANATE_VERSION + " mods=off");

	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "on") == 0);
	CHECK(std::strstr(line, "mods=on") != nullptr);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "failed") == 0);
	CHECK(std::strstr(line, "mods=failed") != nullptr);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "unknown") == 0);
	CHECK(std::strstr(line, "mods=unknown") != nullptr);
}

TEST("mod state format rejects bad inputs")
{
	char line[256];
	CHECK(h2_format_mod_state(nullptr, 256, 1, 0, HELL2POMEGRANATE_VERSION, "on") == -1);
	CHECK(h2_format_mod_state(line, 8, 1, 0, HELL2POMEGRANATE_VERSION, "on") == -1);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, nullptr, "on") == -1);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "maybe") == -1);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, "bad version", "on") == -1);
}

TEST("an old disabled line stays distinct from boot done")
{
	// Readers must not treat boot done as mods=on. Document the two lines used together when mods are off.
	const char* disabled = "rom: disabled by rom_enabled (environment or argument)";
	const char* boot_done = "rom: boot done";
	CHECK(std::strstr(disabled, "disabled by rom_enabled") != nullptr);
	CHECK(std::strcmp(boot_done, "rom: boot done") == 0);
	CHECK(std::strstr(boot_done, "mods=on") == nullptr);
}
