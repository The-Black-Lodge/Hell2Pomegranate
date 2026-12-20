// The animation table search and the private functions of the MelSkin known mod patch (#152).
#include "test.hpp"

#include "hell2pomegranate/animation_hue.hpp"
#include "hell2pomegranate/mod_patches.hpp"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <cstring>
#include <utility>
#include <vector>

using namespace h2test;
namespace hue = hell2pomegranate::animation_hue;

// ---- The animation table ----

namespace
{
	// A robin_hood table with the Mac layout. Insert keys in order: an entry goes to its home slot or the next free one.
	struct fake_table
	{
		std::vector<std::uint8_t> entries;
		std::vector<std::uint8_t> info;
		hue::table t{};

		explicit fake_table(std::uint64_t mask)
		{
			entries.assign((mask + 1 + 32) * hue::kEntrySize, 0);
			info.assign(mask + 1 + 32, 0);
			info.back()       = 1; // robin_hood's end marker
			t.hash_multiplier = 0xc4ceb9fe1a85ec53ull;
			t.entries         = entries.data();
			t.info            = info.data();
			t.mask            = mask;
			t.info_inc        = 32;
			t.info_hash_shift = 0;
		}

		std::pair<std::uint64_t, std::uint32_t> home(std::uint32_t key) const
		{
			std::uint64_t h = t.hash_multiplier * key;
			h ^= h >> 33;
			return {(h >> 5) & t.mask, t.info_inc + static_cast<std::uint32_t>((h & 0x1f) >> t.info_hash_shift)};
		}

		void insert(std::uint32_t key, void* value)
		{
			auto [index, slot_info] = home(key);
			while (info[index] != 0)
			{
				index++;
				slot_info += t.info_inc;
			}
			info[index] = static_cast<std::uint8_t>(slot_info);
			std::memcpy(entries.data() + index * hue::kEntrySize, &key, sizeof key);
			std::memcpy(entries.data() + index * hue::kEntrySize + 8, &value, sizeof value);
			t.count++;
		}
	};
} // namespace

TEST("the animation table search finds each key and only those keys")
{
	fake_table table(63);
	int a = 0, b = 0, c = 0;
	table.insert(1001, &a);
	table.insert(2002, &b);

	// A key with the same home slot and info as 1001, so the search has to go to the next slot.
	std::uint32_t same = 0;
	for (std::uint32_t key = 3000; key < 300000 && !same; key++)
	{
		if (key != 1001 && key != 2002 && table.home(key) == table.home(1001))
		{
			same = key;
		}
	}
	CHECK(same != 0);
	table.insert(same, &c);

	CHECK(hue::find(&table.t, 1001) == &a);
	CHECK(hue::find(&table.t, 2002) == &b);
	CHECK(hue::find(&table.t, same) == &c);
	CHECK(hue::find(&table.t, 4242) == nullptr);
	CHECK(hue::find(&table.t, 0) == nullptr);
}

TEST("the animation table search refuses a table that is not complete")
{
	fake_table table(15);
	int a = 0;
	table.insert(7, &a);
	CHECK(hue::find(&table.t, 7) == &a);
	CHECK(hue::find(nullptr, 7) == nullptr);

	auto broken = table.t;
	broken.mask = 0;
	CHECK(hue::find(&broken, 7) == nullptr);
	broken          = table.t;
	broken.entries  = nullptr;
	CHECK(hue::find(&broken, 7) == nullptr);
	broken          = table.t;
	broken.info     = nullptr;
	CHECK(hue::find(&broken, 7) == nullptr);
	broken          = table.t;
	broken.info_inc = 0;
	CHECK(hue::find(&broken, 7) == nullptr);
	broken                 = table.t;
	broken.info_hash_shift = 40;
	CHECK(hue::find(&broken, 7) == nullptr);
}

TEST("the hue is the float at 0x1a8 of the animation")
{
	std::vector<std::uint8_t> animation(0x200, 0);
	float* h = hue::hue(animation.data());
	CHECK(reinterpret_cast<std::uint8_t*>(h) == animation.data() + 0x1a8);
	*h = 0.408f;
	float stored = 0;
	std::memcpy(&stored, animation.data() + 0x1a8, sizeof stored);
	CHECK(stored == 0.408f);
	CHECK(hue::hue(nullptr) == nullptr);
}

// ---- Private functions of a known mod patch ----

namespace
{
	std::vector<std::pair<std::string, double>> g_calls;

	int fake_set_animation_hue(lua_State* L)
	{
		g_calls.emplace_back(luaL_checkstring(L, 1), luaL_checknumber(L, 2));
		lua_pushboolean(L, 1);
		return 1;
	}

	const luaL_Reg kFakeFunctions[] = {{"set_animation_hue", fake_set_animation_hue}, {nullptr, nullptr}};

	const std::string kAnchor = "local isMicrosoftStore = rom.paths.GameInstall() ~= rom.paths.Ship()";

	// A Lua state with an environment table at index 1: { mod = {} }, with _G for anything else.
	lua_State* new_state_with_env()
	{
		lua_State* L = luaL_newstate();
		luaL_openlibs(L);
		lua_newtable(L);
		lua_newtable(L);
		lua_setfield(L, 1, "mod");
		lua_newtable(L);
		lua_pushglobaltable(L);
		lua_setfield(L, -2, "__index");
		lua_setmetatable(L, 1);
		return L;
	}
} // namespace

TEST("a patch with private functions gets them as a local, and nothing else does")
{
	hell2pomegranate::mod_patches::register_private("animation_hue", kFakeFunctions);
	for (const auto& name : special_names())
	{
		const auto file = new_folder(name) / "plugins" / "zerp-MelSkin" / "memory_patches.lua";
		write(file, kAnchor + "\nlocal base_address = rom.memory.get_module_base_address()\n");
		g_calls.clear();

		lua_State* L = new_state_with_env();
		CHECK_FOR(hell2pomegranate::mod_patches::load(L, file.string(), "bt", 1) == 1 && lua_isfunction(L, -1), name);

		lua_Debug ar{};
		lua_pushvalue(L, -1);
		lua_getinfo(L, ">S", &ar);
		CHECK_FOR(std::string(ar.source) == "@" + file.string(), name);

		// The Windows code would raise: rom is nil here.
		CHECK_FOR(lua_pcall(L, 0, 0, 0) == LUA_OK, name);

		lua_getfield(L, 1, "mod");
		lua_getfield(L, -1, "UpdateCustomLaurelHue");
		lua_pushnumber(L, 0.25);
		CHECK_FOR(lua_pcall(L, 1, 0, 0) == LUA_OK, name);
		lua_pop(L, 1);
		CHECK_FOR(g_calls.size() == 8, name);
		bool all = !g_calls.empty() && g_calls.front().first == "CustomLaurelBurnA" && g_calls.back().first == "CustomLaurelBurnD_Ambient";
		for (const auto& [animation, value] : g_calls)
		{
			all = all && value == 0.25;
		}
		CHECK_FOR(all, name);

		lua_getfield(L, 1, "hell2pomegranate");
		CHECK_FOR(lua_isnil(L, -1), name);
		lua_getglobal(L, "hell2pomegranate");
		CHECK_FOR(lua_isnil(L, -1), name);
		lua_close(L);
	}
}

TEST("a patch without its private functions leaves the file unchanged")
{
	hell2pomegranate::mod_patches::register_private("animation_hue", nullptr);
	const auto file = new_folder("no-private") / "plugins" / "zerp-MelSkin" / "memory_patches.lua";
	write(file, kAnchor + "\n");
	lua_State* L = new_state_with_env();
	const int top = lua_gettop(L);
	CHECK(hell2pomegranate::mod_patches::load(L, file.string(), "bt", 1) == -1);
	CHECK(lua_gettop(L) == top);
	lua_close(L);
	hell2pomegranate::mod_patches::register_private("animation_hue", kFakeFunctions);
}

TEST("a patched file that does not compile gives nil and a message, as loadfile")
{
	hell2pomegranate::mod_patches::register_private("animation_hue", kFakeFunctions);
	const auto file = new_folder("bad-lua") / "plugins" / "zerp-MelSkin" / "memory_patches.lua";
	write(file, kAnchor + "\nthis is not Lua\n");
	lua_State* L = new_state_with_env();
	CHECK(hell2pomegranate::mod_patches::load(L, file.string(), "bt", 1) == 2);
	CHECK(lua_isnil(L, -2) && lua_isstring(L, -1));
	lua_close(L);
}
