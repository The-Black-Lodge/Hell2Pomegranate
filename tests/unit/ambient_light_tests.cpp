// The ambient light offsets and the AmbientLightingRando known mod patch (#154).
#include "test.hpp"

#include "hell2pomegranate/ambient_light.hpp"
#include "hell2pomegranate/mod_patches.hpp"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

using namespace h2test;
namespace light = hell2pomegranate::ambient_light;

// ---- The light in the World ----

TEST("the ambient light is at 0x90 of the World, and its map file color at 0x70 of the MapData")
{
	std::vector<std::uint8_t> world(0x200, 0);
	std::vector<std::uint8_t> map_data(0x100, 0);

	CHECK(reinterpret_cast<std::uint8_t*>(light::light(world.data())) == world.data() + 0x90);
	CHECK(light::light(nullptr) == nullptr);

	CHECK(light::default_light(world.data()) == nullptr); // no MapData yet
	const std::uint8_t* pointer = map_data.data();
	std::memcpy(world.data() + 0xa0, &pointer, sizeof pointer);
	CHECK(reinterpret_cast<const std::uint8_t*>(light::default_light(world.data())) == map_data.data() + 0x70);
	CHECK(light::default_light(nullptr) == nullptr);
}

TEST("only 3 small finite numbers look like a color")
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float inf = std::numeric_limits<float>::infinity();
	const float ok[3]       = {0.5f, 0.25f, 1.0f};
	const float bright[3]   = {2.0f, 0.0f, 0.0f};
	const float with_nan[3] = {0.5f, nan, 0.5f};
	const float with_inf[3] = {0.5f, 0.5f, inf};
	const float big[3]      = {1e20f, 0.5f, 0.5f};
	CHECK(light::looks_like_color(ok));
	CHECK(light::looks_like_color(bright));
	CHECK(!light::looks_like_color(with_nan));
	CHECK(!light::looks_like_color(with_inf));
	CHECK(!light::looks_like_color(big));
	CHECK(!light::looks_like_color(nullptr));
}

// ---- The patch ----

namespace
{
	// The light of a fake map. With no map, the fake functions return nil, as the real ones do.
	bool g_have_map       = true;
	float g_light[3]      = {};
	float g_map_file[3]   = {};
	int g_set_calls       = 0;

	int fake_get(lua_State* L)
	{
		if (!g_have_map)
		{
			lua_pushnil(L);
			return 1;
		}
		for (float v : g_light)
		{
			lua_pushnumber(L, v);
		}
		return 3;
	}

	int fake_set(lua_State* L)
	{
		g_set_calls++;
		if (!g_have_map)
		{
			lua_pushboolean(L, 0);
			return 1;
		}
		for (int i = 0; i < 3; i++)
		{
			g_light[i] = static_cast<float>(luaL_checknumber(L, i + 1));
		}
		lua_pushboolean(L, 1);
		return 1;
	}

	int fake_get_default(lua_State* L)
	{
		if (!g_have_map)
		{
			lua_pushnil(L);
			return 1;
		}
		for (float v : g_map_file)
		{
			lua_pushnumber(L, v);
		}
		return 3;
	}

	const luaL_Reg kFakeFunctions[] = {
	    {"get_map_ambient_light", fake_get},
	    {"set_map_ambient_light", fake_set},
	    {"get_map_default_ambient_light", fake_get_default},
	    {nullptr, nullptr},
	};

	// The start of imgui.lua in AmbientLightingRando 0.0.1, to the ImGui window.
	const std::string kImgui = R"LUA(local roomCache = {}

function mod.ClearCache()
    roomCache = {}
end

local base_address = rom.memory.get_module_base_address()
local sgg_world_ptr_ptr = base_address:add(0x4DCC1B0)

function SetMapAmbientLight(vector)
    vector = vector or {}
    local sgg_world_ptr = sgg_world_ptr_ptr:deref()
end

function GetMapAmbientLight()
    local sgg_world_ptr = sgg_world_ptr_ptr:deref()
end

function ResetMapAmbientLight()
    local sgg_world_ptr = sgg_world_ptr_ptr:deref()
end

rom.gui.add_imgui(function ()
    DrawMenu()
end)

windows_free = true
)LUA";

	// A Lua state with an environment table at index 1: mod, and a rom whose get_module_base_address raises, as on
	// macOS. rom.gui.add_imgui sets imgui_added in the environment.
	lua_State* new_state_with_env()
	{
		lua_State* L = luaL_newstate();
		luaL_openlibs(L);
		lua_newtable(L);
		const char* setup = R"LUA(
			local env = ...
			env.mod = {}
			env.rom = {
				memory = { get_module_base_address = function() error("Windows only") end },
				gui = { add_imgui = function(f) env.imgui_added = type(f) == "function" end },
			}
			setmetatable(env, { __index = _G })
		)LUA";
		luaL_loadstring(L, setup);
		lua_pushvalue(L, 1);
		lua_call(L, 1, 0);
		return L;
	}

	// Runs `code` with the environment at index 1 as _ENV. True if it did not raise.
	bool run(lua_State* L, const char* code)
	{
		if (luaL_loadstring(L, code) != LUA_OK)
		{
			lua_pop(L, 1);
			return false;
		}
		lua_pushvalue(L, 1);
		lua_setupvalue(L, -2, 1);
		const bool ok = lua_pcall(L, 0, 0, 0) == LUA_OK;
		if (!ok)
		{
			lua_pop(L, 1);
		}
		return ok;
	}

	bool env_is_true(lua_State* L, const char* name)
	{
		lua_getfield(L, 1, name);
		const bool value = lua_toboolean(L, -1);
		lua_pop(L, 1);
		return value;
	}
} // namespace

TEST("the AmbientLightingRando patch skips the Windows code and keeps the rest of the file")
{
	for (const auto& name : special_names())
	{
		const auto mod  = new_folder(name) / "plugins" / "zerp-AmbientLightingRando";
		const auto file = mod / "imgui.lua";
		write(file, kImgui);
		std::string out;
		CHECK_FOR(hell2pomegranate::mod_patches::apply(file.string(), out), name);
		const auto skip   = out.find("if false then\nlocal base_address = rom.memory.get_module_base_address()");
		const auto finish = out.find("end\n-- Hell2Pomegranate (known mod patch, #154)");
		CHECK_FOR(skip != std::string::npos && finish != std::string::npos && skip < finish, name);
		CHECK_FOR(finish < out.find("rom.gui.add_imgui(function ()") && out.ends_with("windows_free = true\n"), name);
		CHECK_FOR(read(file) == kImgui, name); // the mod's own file never changes

		CHECK_FOR(!hell2pomegranate::mod_patches::apply((mod / "main.lua").string(), out), name);
		CHECK_FOR(!hell2pomegranate::mod_patches::apply((new_folder(name) / "plugins" / "zerp-MelSkin" / "imgui.lua").string(), out), name);
	}
}

TEST("the AmbientLightingRando patch loads unchanged unless both of its anchors are found")
{
	hell2pomegranate::mod_patches::register_private("ambient_light", kFakeFunctions);
	const auto file = new_folder("ambient-changed") / "plugins" / "zerp-AmbientLightingRando" / "imgui.lua";
	std::string out;
	for (const std::string& text : {
	         std::string("local base_address = rom.memory.get_module_base_address()\n"), // no ImGui window
	         std::string("rom.gui.add_imgui(function ()\nend)\n"),                       // no Windows code
	         kImgui + "rom.gui.add_imgui(function ()\nend)\n",                           // two windows
	     })
	{
		write(file, text);
		CHECK(!hell2pomegranate::mod_patches::apply(file.string(), out));
		lua_State* L = new_state_with_env();
		const int top = lua_gettop(L);
		CHECK(hell2pomegranate::mod_patches::load(L, file.string(), "bt", 1) == -1);
		CHECK(lua_gettop(L) == top);
		lua_close(L);
	}
}

TEST("the patched AmbientLightingRando functions get, set and reset the light of the map")
{
	hell2pomegranate::mod_patches::register_private("ambient_light", kFakeFunctions);
	for (const auto& name : special_names())
	{
		const auto file = new_folder(name) / "plugins" / "zerp-AmbientLightingRando" / "imgui.lua";
		write(file, kImgui);
		g_have_map = true;
		const float start[3] = {0.4f, 0.5f, 0.6f};
		const float from_file[3] = {0.25f, 0.5f, 0.75f};
		std::memcpy(g_light, start, sizeof g_light);
		std::memcpy(g_map_file, from_file, sizeof g_map_file);
		g_set_calls = 0;

		lua_State* L = new_state_with_env();
		CHECK_FOR(hell2pomegranate::mod_patches::load(L, file.string(), "bt", 1) == 1 && lua_isfunction(L, -1), name);
		CHECK_FOR(lua_pcall(L, 0, 0, 0) == LUA_OK, name); // the Windows code would raise
		CHECK_FOR(env_is_true(L, "imgui_added") && env_is_true(L, "windows_free"), name);

		CHECK_FOR(run(L, "local v = GetMapAmbientLight(); ok = #v == 3 and math.abs(v[1] - 0.4) < 1e-6 and math.abs(v[3] - 0.6) < 1e-6"), name);
		CHECK_FOR(env_is_true(L, "ok"), name);

		// A missing component keeps its value, as on Windows.
		CHECK_FOR(run(L, "SetMapAmbientLight({ 0.1, nil, 0.9 })"), name);
		CHECK_FOR(g_light[0] == 0.1f && g_light[1] == 0.5f && g_light[2] == 0.9f, name);

		CHECK_FOR(run(L, "ResetMapAmbientLight()"), name);
		CHECK_FOR(std::memcmp(g_light, from_file, sizeof g_light) == 0, name);

		// With no map: no error, nothing set, and a black light to work on.
		g_have_map  = false;
		g_set_calls = 0;
		CHECK_FOR(run(L, "SetMapAmbientLight({ 1, 1, 1 }); ResetMapAmbientLight(); local v = GetMapAmbientLight(); ok = #v == 3 and v[1] == 0"), name);
		CHECK_FOR(env_is_true(L, "ok") && g_set_calls == 0, name);

		lua_getfield(L, 1, "hell2pomegranate");
		CHECK_FOR(lua_isnil(L, -1), name);
		lua_close(L);
	}
}
