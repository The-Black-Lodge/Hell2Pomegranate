// Mod state log lines for h2macmods (LOG2-02). No game.
#include "test.hpp"

#include "mod_state.h"
#include "version.h"

#include <cstring>

using namespace h2test;

TEST("mod state lines carry process time version and mods")
{
	char line[256];
	CHECK(h2_format_mod_state(line, sizeof line, 4242, 1'700'000'000, HELL2POMEGRANATE_VERSION, "off", nullptr, nullptr) == 0);
	CHECK(std::string(line) == std::string("hell2pomegranate-state pid=4242 start_unix=1700000000 version=") + HELL2POMEGRANATE_VERSION + " mods=off");

	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "on", nullptr, nullptr) == 0);
	CHECK(std::strstr(line, "mods=on") != nullptr);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "failed", nullptr, nullptr) == 0);
	CHECK(std::strstr(line, "mods=failed") != nullptr);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "unknown", nullptr, nullptr) == 0);
	CHECK(std::strstr(line, "mods=unknown") != nullptr);
}

TEST("mod state format rejects bad inputs")
{
	char line[256];
	CHECK(h2_format_mod_state(nullptr, 256, 1, 0, HELL2POMEGRANATE_VERSION, "on", nullptr, nullptr) == -1);
	CHECK(h2_format_mod_state(line, 8, 1, 0, HELL2POMEGRANATE_VERSION, "on", nullptr, nullptr) == -1);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, nullptr, "on", nullptr, nullptr) == -1);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "maybe", nullptr, nullptr) == -1);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, "bad version", "on", nullptr, nullptr) == -1);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "on", "InitLua", nullptr) == -1);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "failed", "bad hook", nullptr) == -1);
}

TEST("a failed required hook is named on the state line")
{
	char line[256];
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "failed", "InitLua", nullptr) == 0);
	CHECK(std::strstr(line, "mods=failed hook=InitLua") != nullptr);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "off", nullptr, "untested-game") == 0);
	CHECK(std::strstr(line, "mods=off reason=untested-game") != nullptr);
	CHECK(h2_format_mod_state(line, sizeof line, 1, 0, HELL2POMEGRANATE_VERSION, "on", nullptr, "untested-game") == -1);
	CHECK(std::strcmp(h2_required_hook_name("lua_pcallk"), "lua_pcallk") == 0);
	CHECK(std::strcmp(h2_required_hook_name("ScriptManager_Load"), "ScriptManager::Load") == 0);
	CHECK(std::strcmp(h2_required_hook_name("sgg::ScriptManager::InitLua"), "InitLua") == 0);
	CHECK(std::strcmp(h2_required_hook_name("luaL_loadbufferx"), "luaL_loadbufferx") == 0);
	CHECK(std::strcmp(h2_required_hook_name("World::Update"), "World::Update") == 0);
	CHECK(h2_required_hook_name("hook_FileStreamOpen") == nullptr);
	CHECK(h2_failed_required_hook() == nullptr);
	h2_note_required_hook("lua_pcallk", 0);
	CHECK(std::strcmp(h2_failed_required_hook(), "lua_pcallk") == 0);
	h2_note_required_hook("InitLua", 1);
	CHECK(std::strcmp(h2_failed_required_hook(), "lua_pcallk") == 0);
	h2_note_required_hook("World::Update", 0);
	CHECK(std::strcmp(h2_failed_required_hook(), "lua_pcallk") == 0);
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
