// Hell2Pomegranate: the private functions "animation_hue" for the MelSkin known mod patch (#152, mod_patches.cpp).
// They are not part of the rom API. See animation_hue.hpp.
#include "hades2/pdb_symbol_map.hpp"
#include "hell2pomegranate/animation_hue.hpp"
#include "hell2pomegranate/mod_patches.hpp"
#include "logger/logger.hpp"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

#include <cmath>
#include <set>

namespace lua::hades::data
{
	unsigned int get_hash_guid_from_string(std::string str); // bindings/hades/data.cpp
}

namespace
{
	using namespace hell2pomegranate;

	float* hue_of(const char* name)
	{
		static const auto* table = big::hades2_symbol_to_address["sgg::GameDataManager::sAnimationData"].as<const animation_hue::table*>();
		if (!table)
		{
			return nullptr;
		}
		const auto key = lua::hades::data::get_hash_guid_from_string(name);
		return key ? animation_hue::hue(animation_hue::find(table, key)) : nullptr;
	}

	// A hue that the game loaded from SJSON is a small number. Anything else means that the layout is not what we
	// expect, so nothing is written.
	bool looks_like_hue(float value)
	{
		return std::isfinite(value) && std::fabs(value) <= 1.0f;
	}

	// set_animation_hue(name, hue): true if the animation was found and changed.
	int set_animation_hue(lua_State* L)
	{
		const char* name = luaL_checkstring(L, 1);
		const auto value = static_cast<float>(luaL_checknumber(L, 2));
		float* hue = hue_of(name);
		if (!hue)
		{
			lua_pushboolean(L, 0);
			return 1;
		}
		static std::set<std::string> logged;
		const bool first = logged.insert(name).second;
		if (!looks_like_hue(*hue))
		{
			if (first)
			{
				LOG(ERROR) << "Animation hue not changed: " << name << " has an unexpected value (" << *hue << ").";
			}
			lua_pushboolean(L, 0);
			return 1;
		}
		if (first)
		{
			LOG(INFO) << "Animation hue: " << name << " " << *hue << " -> " << value;
		}
		*hue = value;
		lua_pushboolean(L, 1);
		return 1;
	}

	// get_animation_hue(name): the hue, or nil if the animation was not found.
	int get_animation_hue(lua_State* L)
	{
		const float* hue = hue_of(luaL_checkstring(L, 1));
		if (!hue)
		{
			lua_pushnil(L);
			return 1;
		}
		lua_pushnumber(L, *hue);
		return 1;
	}

	const luaL_Reg kFunctions[] = {
	    {"set_animation_hue", set_animation_hue},
	    {"get_animation_hue", get_animation_hue},
	    {nullptr, nullptr},
	};

} // namespace

void hell2pomegranate::animation_hue::register_private_functions()
{
	mod_patches::register_private("animation_hue", kFunctions);
}
