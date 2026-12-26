// Hell2Pomegranate: the private functions "ambient_light" for the AmbientLightingRando known mod patch (#154,
// mod_patches.cpp). They are not part of the rom API. See ambient_light.hpp.
#include "hades2/pdb_symbol_map.hpp"
#include "hell2pomegranate/ambient_light.hpp"
#include "hell2pomegranate/mod_patches.hpp"
#include "logger/logger.hpp"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

namespace
{
	using namespace hell2pomegranate;

	// The value of sgg::world (a sgg::World*), or nullptr before the game makes the World.
	void* world()
	{
		static void* const* const address = big::hades2_symbol_to_address["sgg::world"].as<void* const*>();
		return address ? *address : nullptr;
	}

	// Logs one time that the light does not look like a color.
	bool checked(const float* rgb, const char* what)
	{
		if (ambient_light::looks_like_color(rgb))
		{
			return true;
		}
		static bool logged = false;
		if (rgb && !logged)
		{
			logged = true;
			LOG(ERROR) << "Ambient light not used: the " << what << " has unexpected values (" << rgb[0] << ", " << rgb[1]
			           << ", " << rgb[2] << ").";
		}
		return false;
	}

	int push_color(lua_State* L, const float* rgb)
	{
		for (int i = 0; i < 3; i++)
		{
			lua_pushnumber(L, rgb[i]);
		}
		return 3;
	}

	// get_map_ambient_light(): r, g, b, or nil if there is no map.
	int get_map_ambient_light(lua_State* L)
	{
		const float* rgb = ambient_light::light(world());
		if (!checked(rgb, "light of the map"))
		{
			lua_pushnil(L);
			return 1;
		}
		return push_color(L, rgb);
	}

	// set_map_ambient_light(r, g, b): true if the light was changed.
	int set_map_ambient_light(lua_State* L)
	{
		const float value[3] = {static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2)),
		                        static_cast<float>(luaL_checknumber(L, 3))};
		float* rgb = ambient_light::light(world());
		if (!checked(rgb, "light of the map") || !ambient_light::looks_like_color(value))
		{
			lua_pushboolean(L, 0);
			return 1;
		}
		static bool logged = false;
		if (!logged)
		{
			logged = true;
			LOG(INFO) << "Ambient light: (" << rgb[0] << ", " << rgb[1] << ", " << rgb[2] << ") -> (" << value[0] << ", "
			          << value[1] << ", " << value[2] << ")";
		}
		for (int i = 0; i < 3; i++)
		{
			rgb[i] = value[i];
		}
		lua_pushboolean(L, 1);
		return 1;
	}

	// get_map_default_ambient_light(): the AmbientLightColor of the map file as r, g, b, or nil.
	int get_map_default_ambient_light(lua_State* L)
	{
		const float* rgb = ambient_light::default_light(world());
		if (!checked(rgb, "AmbientLightColor of the map"))
		{
			lua_pushnil(L);
			return 1;
		}
		return push_color(L, rgb);
	}

	const luaL_Reg kFunctions[] = {
	    {"get_map_ambient_light", get_map_ambient_light},
	    {"set_map_ambient_light", set_map_ambient_light},
	    {"get_map_default_ambient_light", get_map_default_ambient_light},
	    {nullptr, nullptr},
	};
} // namespace

void hell2pomegranate::ambient_light::register_private_functions()
{
	mod_patches::register_private("ambient_light", kFunctions);
}
