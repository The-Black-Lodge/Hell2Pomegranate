// The larger static vertex buffer and the MelModelSwap known mod patch (#156, #160).
#include "test.hpp"

#include "hell2pomegranate/mod_patches.hpp"
#include "hell2pomegranate/model_swap.hpp"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <cstring>
#include <vector>

using namespace h2test;
namespace swap = hell2pomegranate::model_swap;

// ---- The buffer ----

namespace
{
	constexpr std::uint64_t kOld = 0xA00000;
	constexpr std::uint64_t kNew = 0x1400000;

	// The new buffer that the fake addResource gives, and the desc that it got.
	int g_new_buffer           = 0;
	bool g_give_buffer         = true;
	int g_add_resource_calls   = 0;
	std::vector<std::uint8_t> g_desc;

	void fake_add_resource(void* desc, std::uint64_t* token)
	{
		g_add_resource_calls++;
		g_desc.assign(static_cast<std::uint8_t*>(desc), static_cast<std::uint8_t*>(desc) + swap::kBufferLoadDescSize);
		*token = 7;
		void** buffer = nullptr;
		std::memcpy(&buffer, desc, sizeof buffer);
		if (g_give_buffer)
		{
			*buffer = &g_new_buffer;
		}
	}

	template<typename T>
	T at(const std::vector<std::uint8_t>& bytes, std::size_t offset)
	{
		T value;
		std::memcpy(&value, bytes.data() + offset, sizeof value);
		return value;
	}

	template<typename T>
	void put(std::vector<std::uint8_t>& bytes, std::size_t offset, T value)
	{
		std::memcpy(bytes.data() + offset, &value, sizeof value);
	}

	// Fake gShaderEffects and gStaticDrawBuffers: 3 buffers, and effect 34 uses buffer 2 of 10 MB.
	struct fake_game
	{
		std::vector<std::uint8_t> effects = std::vector<std::uint8_t>(swap::kShaderEffectCount * swap::kShaderEffectSize, 0);
		std::vector<std::uint8_t> buffers = std::vector<std::uint8_t>(3 * swap::kGeometryBuffersSize, 0);
		int old_buffer                    = 0;
		std::uint8_t* vector[3]           = {};

		fake_game()
		{
			put<std::uint32_t>(effects, 34 * swap::kShaderEffectSize + swap::kGeometryBufferIndexOffset, 2);
			put<void*>(buffers, 2 * swap::kGeometryBuffersSize + swap::kBufferOffset, &old_buffer);
			put<std::uint64_t>(buffers, 2 * swap::kGeometryBuffersSize + swap::kBufferSizeOffset, kOld);
			put<std::uint64_t>(buffers, 1 * swap::kGeometryBuffersSize + swap::kBufferSizeOffset, kOld);
			vector[0] = buffers.data();
			vector[1] = buffers.data() + buffers.size();
			vector[2] = vector[1];
		}

		swap::game game()
		{
			return {effects.data(), vector, fake_add_resource};
		}

		void* buffer(int index) const
		{
			return at<void*>(buffers, index * swap::kGeometryBuffersSize + swap::kBufferOffset);
		}

		std::uint64_t size(int index) const
		{
			return at<std::uint64_t>(buffers, index * swap::kGeometryBuffersSize + swap::kBufferSizeOffset);
		}
	};
} // namespace

TEST("the buffer of the effect gets a new buffer of the new size, with the desc of the game")
{
	fake_game fake;
	g_give_buffer        = true;
	g_add_resource_calls = 0;
	const auto before    = fake.buffers;
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 34, kNew, kOld) == swap::result::grown);
	CHECK(fake.buffer(2) == &g_new_buffer && fake.size(2) == kNew);
	CHECK(std::memcmp(fake.buffers.data(), before.data(), 2 * swap::kGeometryBuffersSize) == 0); // the others stay

	CHECK(g_add_resource_calls == 1 && g_desc.size() == 0x88);
	CHECK(at<std::uint64_t>(g_desc, 0x08) == 0); // no data
	CHECK(at<std::uint64_t>(g_desc, 0x10) == kNew);
	CHECK(at<std::uint32_t>(g_desc, 0x1c) == 3 && at<std::uint32_t>(g_desc, 0x20) == 4 && at<std::uint32_t>(g_desc, 0x64) == 0x200);
	std::vector<std::uint8_t> rest = g_desc;
	for (std::size_t offset : {0x0, 0x10, 0x1c, 0x20, 0x64})
	{
		std::memset(rest.data() + offset, 0, offset == 0x0 || offset == 0x10 ? 8 : 4);
	}
	CHECK(rest == std::vector<std::uint8_t>(0x88, 0));

	// The mod file runs again (a reload): nothing changes.
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 34, kNew, kOld) == swap::result::already_grown);
	CHECK(g_add_resource_calls == 1);
}

TEST("the buffer does not change if the effect, the sizes or the game are not as expected")
{
	fake_game fake;
	g_give_buffer        = true;
	g_add_resource_calls = 0;
	const auto before    = fake.buffers;

	CHECK(swap::grow_static_vertex_buffer(fake.game(), 40, kNew, kOld) == swap::result::bad_arguments);
	CHECK(swap::grow_static_vertex_buffer(fake.game(), -1, kNew, kOld) == swap::result::bad_arguments);
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 34, kOld, kOld) == swap::result::bad_arguments);
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 34, kOld, kNew) == swap::result::bad_arguments);
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 34, kNew, 0) == swap::result::bad_arguments);
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 34, swap::kMaxBufferSize + 0x100000, kOld) == swap::result::bad_arguments);

	CHECK(swap::grow_static_vertex_buffer({nullptr, fake.vector, fake_add_resource}, 34, kNew, kOld) == swap::result::no_game);
	CHECK(swap::grow_static_vertex_buffer({fake.effects.data(), nullptr, fake_add_resource}, 34, kNew, kOld) == swap::result::no_game);
	CHECK(swap::grow_static_vertex_buffer({fake.effects.data(), fake.vector, nullptr}, 34, kNew, kOld) == swap::result::no_game);

	// Effect 0 uses buffer 0, which has a size of 0.
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 0, kNew, kOld) == swap::result::unexpected_size);

	// An index past the end of the vector, and an empty vector (no buffers made yet).
	put<std::uint32_t>(fake.effects, 5 * swap::kShaderEffectSize + swap::kGeometryBufferIndexOffset, 3);
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 5, kNew, kOld) == swap::result::no_buffer);
	std::uint8_t* empty[3] = {};
	CHECK(swap::grow_static_vertex_buffer({fake.effects.data(), empty, fake_add_resource}, 34, kNew, kOld) == swap::result::no_buffer);

	CHECK(g_add_resource_calls == 0);

	g_give_buffer = false;
	CHECK(swap::grow_static_vertex_buffer(fake.game(), 34, kNew, kOld) == swap::result::add_resource_failed);
	g_give_buffer = true;
	CHECK(fake.buffers == before);
}

// ---- The patch ----

namespace
{
	double g_address         = 0x1001566fc;
	bool g_have_address      = true;
	std::vector<double> g_grow_args;

	int fake_address(lua_State* L)
	{
		if (!g_have_address)
		{
			lua_pushnil(L);
			return 1;
		}
		lua_pushnumber(L, g_address);
		return 1;
	}

	int fake_grow(lua_State* L)
	{
		g_grow_args = {luaL_checknumber(L, 1), luaL_checknumber(L, 2), luaL_checknumber(L, 3)};
		lua_pushboolean(L, 1);
		return 1;
	}

	const luaL_Reg kFakeFunctions[] = {
	    {"granny_animation_create_address", fake_address},
	    {"grow_static_vertex_buffer", fake_grow},
	    {nullptr, nullptr},
	};

	// granny_anim_swap.lua in MelModelSwap 0.2.0, with most of the animation table cut out. The file has no line end
	// at its end.
	const std::string kAnimSwap = R"LUA(local isMicrosoftStore = rom.paths.GameInstall() ~= rom.paths.Ship()

if isMicrosoftStore then
    rom.log.warning("MS Store install detected, proportions might be incorrect and pink cylinders might appear.")
    return
end

local ok, base_address = pcall(rom.memory.get_module_base_address)
if not ok then
    rom.log.warning("Unable to get base_address, possibly being run using H2Pom. Skipping rom.memory patches.")
    return
end

local ani_swap_lookup = {
    ["Axe_Weapon_Base_DashAntic_N_02"] = true,
}

local prefix_map = {
    Zagreus_Melinoe_Mesh = "Zagreus_",
}

local granny_anim_create_addr = rom.memory.scan_pattern("48 89 5C 24 10 48 89 7C 24 18 55 48 8D 6C 24 B1")
if not granny_anim_create_addr:is_null() then
    rom.memory.dynamic_hook("granny_anim_create_hook", "void", {"uint64_t", "uint32_t", "uint32_t", "uint32_t", "bool"}, granny_anim_create_addr, {
        function (_, this, name, grannyAnim, modelFileName, reverse)
            local g = grannyAnim:get()
            if prefix_map[modelFileName:get()] and ani_swap_lookup[g] then
                grannyAnim:set(prefix_map[modelFileName:get()] .. g)
            end
            return true
        end,
        nil
    })
end

-- TODO: remove once this is part of h2m

-- sgg::ForgeEffectData sgg::gShaderEffects[40]
local g_shader_effects = base_address:add(0x171AB70)

local add_resource_addr = rom.memory.scan_pattern("40 55 53 56 41 54 41 56 48 8D 6C 24 E0 48 81 EC 20 01 00 00")
if not add_resource_addr:is_null() then
    local add_resource_call = rom.memory.dynamic_call("void", {"uint64_t", "uint64_t"}, add_resource_addr)

    function GrowStaticVertexBuffer(effect, new_size, old_size)
        local fx = g_shader_effects:add(effect * 0xf28) -- &sgg::gShaderEffects[effect]
        local desc = rom.memory.allocate(0x88)
    end

    GrowStaticVertexBuffer(34, 0x1400000, 0xA00000)
end

-- TODO: remove once we can ship sdb alongside the gpk
local log_offset_addr_table = {
    [0x1AC784] = {
        expected = 0xE6CBF7E8,
        msg = "String database remap failed for %s"
    },
}

for offset, patch in pairs(log_offset_addr_table) do
    if base_address:add(offset):get_dword() == patch.expected then
        base_address:add(offset):patch_byte(0x90):apply()
    end
end)LUA";

	// A Lua state with an environment table at index 1, with a rom that raises in the Windows-only memory functions,
	// as on macOS. dynamic_hook keeps the target and the callback in the environment.
	lua_State* new_state_with_env()
	{
		lua_State* L = luaL_newstate();
		luaL_openlibs(L);
		lua_newtable(L);
		const char* setup = R"LUA(
			local env = ...
			local function windows_only() error("Windows only") end
			local function pointer(address)
				return { address = address, is_null = function(self) return self.address == 0 end }
			end
			env.rom = {
				paths = { GameInstall = function() return "/game" end, Ship = function() return "/game" end },
				memory = {
					get_module_base_address = windows_only,
					dynamic_call = windows_only,
					allocate = windows_only,
					scan_pattern = function() return pointer(0) end, -- unknown pattern
					pointer = { new = pointer },
					dynamic_hook = function(name, ret, params, target, callbacks)
						env.hook_name, env.hook_target, env.hook_pre = name, target, callbacks[1]
					end,
				},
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

	// Loads and runs the patched file. True if it ran without an error.
	bool load_and_run(lua_State* L, const std::filesystem::path& file)
	{
		if (hell2pomegranate::mod_patches::load(L, file.string(), "bt", 1) != 1 || !lua_isfunction(L, -1))
		{
			return false;
		}
		if (lua_pcall(L, 0, 0, 0) != LUA_OK)
		{
			lua_pop(L, 1);
			return false;
		}
		return true;
	}
} // namespace

TEST("the MelModelSwap patch hooks the Mac function and grows the buffer with the Mac layout")
{
	hell2pomegranate::mod_patches::register_private("model_swap", kFakeFunctions);
	for (const auto& name : special_names())
	{
		const auto mod  = new_folder(name) / "plugins" / "zerp-MelModelSwap";
		const auto file = mod / "granny_anim_swap.lua";
		write(file, kAnimSwap);
		std::string out;
		CHECK_FOR(hell2pomegranate::mod_patches::apply(file.string(), out), name);
		CHECK_FOR(read(file) == kAnimSwap, name); // the mod's own file never changes
		CHECK_FOR(!hell2pomegranate::mod_patches::apply((mod / "main.lua").string(), out), name);

		g_have_address = true;
		g_grow_args.clear();
		lua_State* L = new_state_with_env();
		CHECK_FOR(load_and_run(L, file), name); // the Windows code would raise
		CHECK_FOR(run(L, "ok = hook_name == 'granny_anim_create_hook' and hook_target.address == 0x1001566fc"), name);
		CHECK_FOR(env_is_true(L, "ok"), name);
		CHECK_FOR(g_grow_args == std::vector<double>({34, 0x1400000, 0xA00000}), name);

		// The callback of the mod still sees its tables.
		CHECK_FOR(run(L, R"LUA(
			local anim = "Axe_Weapon_Base_DashAntic_N_02"
			local function value(v) return { get = function() return v end, set = function(_, x) anim = x end } end
			hook_pre(nil, 0, value(1), value(anim), value("Zagreus_Melinoe_Mesh"), value(false))
			ok = anim == "Zagreus_Axe_Weapon_Base_DashAntic_N_02"
		)LUA"),
		          name);
		CHECK_FOR(env_is_true(L, "ok"), name);

		lua_getfield(L, 1, "hell2pomegranate");
		CHECK_FOR(lua_isnil(L, -1), name);
		lua_close(L);
	}
}

TEST("the MelModelSwap patch does not hook if the Mac function is not found, and still grows the buffer")
{
	hell2pomegranate::mod_patches::register_private("model_swap", kFakeFunctions);
	const auto file = new_folder("model-swap-no-address") / "plugins" / "zerp-MelModelSwap" / "granny_anim_swap.lua";
	write(file, kAnimSwap);
	g_have_address = false;
	g_grow_args.clear();
	lua_State* L = new_state_with_env();
	CHECK(load_and_run(L, file));
	CHECK(run(L, "ok = hook_name == nil"));
	CHECK(env_is_true(L, "ok"));
	CHECK(g_grow_args.size() == 3);
	lua_close(L);
	g_have_address = true;
}

TEST("the MelModelSwap patch loads unchanged unless all of its anchors are found")
{
	hell2pomegranate::mod_patches::register_private("model_swap", kFakeFunctions);
	const auto file = new_folder("model-swap-changed") / "plugins" / "zerp-MelModelSwap" / "granny_anim_swap.lua";
	std::string out;
	for (const char* anchor : {
	         "local ok, base_address = pcall(rom.memory.get_module_base_address)",
	         "local ani_swap_lookup = {",
	         "if not granny_anim_create_addr:is_null() then",
	         "-- TODO: remove once this is part of h2m",
	         "GrowStaticVertexBuffer(34, 0x1400000, 0xA00000)",
	         "-- TODO: remove once we can ship sdb alongside the gpk",
	     })
	{
		std::string changed = kAnimSwap;
		const auto at       = changed.find(anchor);
		CHECK_FOR(at != std::string::npos, anchor);
		changed.replace(at, std::strlen(anchor), "-- changed by an update");
		for (const std::string& text : {changed, kAnimSwap + "\n" + anchor + "\n"})
		{
			write(file, text);
			CHECK_FOR(!hell2pomegranate::mod_patches::apply(file.string(), out), anchor);
			lua_State* L  = new_state_with_env();
			const int top = lua_gettop(L);
			CHECK_FOR(hell2pomegranate::mod_patches::load(L, file.string(), "bt", 1) == -1, anchor);
			CHECK_FOR(lua_gettop(L) == top, anchor);
			lua_close(L);
		}
	}
}
