// Hell2Pomegranate: the private functions "model_swap" for the MelModelSwap known mod patch (#156, mod_patches.cpp).
// They are not part of the rom API. See model_swap.hpp.
#include "hades2/pdb_symbol_map.hpp"
#include "hell2pomegranate/mod_patches.hpp"
#include "hell2pomegranate/model_swap.hpp"
#include "logger/logger.hpp"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

#include <cmath>
#include <cstdint>

namespace
{
	using namespace hell2pomegranate;

	// sgg::GrannyAnimation::Create(this, HashGuid name, HashGuid grannyAnim, HashGuid modelFileName, bool reverse) at
	// 0x1001566fc: x0, w1, w2, w3 and w4, as on Windows. Thus the dynamic_hook of the mod works as it is.
	constexpr const char* kGrannyAnimationCreate = "_ZN3sgg15GrannyAnimation6CreateENS_8HashGuidES1_S1_b";
	// addResource has two overloads. This is the one for a BufferLoadDesc (0x100384c70).
	constexpr const char* kAddResourceBuffer = "_Z11addResourceP14BufferLoadDescPy";

	// granny_animation_create_address(): the address of sgg::GrannyAnimation::Create, or nil.
	int granny_animation_create_address(lua_State* L)
	{
		static const std::uint64_t address = big::hades2_symbol_to_address.find_mangled(kGrannyAnimationCreate);
		if (!address)
		{
			static bool logged = false;
			if (!logged)
			{
				logged = true;
				LOG(ERROR) << "MelModelSwap: sgg::GrannyAnimation::Create was not found. The animations of the new models do not change.";
			}
			lua_pushnil(L);
			return 1;
		}
		lua_pushnumber(L, static_cast<lua_Number>(address));
		return 1;
	}

	// A whole number from 0 to 2^53, or -1.
	std::int64_t whole_number(lua_State* L, int index)
	{
		const lua_Number value = luaL_checknumber(L, index);
		if (!std::isfinite(value) || value < 0 || value > 9007199254740992.0 || std::floor(value) != value)
		{
			return -1;
		}
		return static_cast<std::int64_t>(value);
	}

	// grow_static_vertex_buffer(effect, new_size, old_size): true if the buffer has new_size after the call.
	int grow_static_vertex_buffer(lua_State* L)
	{
		const std::int64_t effect   = whole_number(L, 1);
		const std::int64_t new_size = whole_number(L, 2);
		const std::int64_t old_size = whole_number(L, 3);

		static const model_swap::game game{
		    big::hades2_symbol_to_address["sgg::gShaderEffects"].as<std::uint8_t*>(),
		    big::hades2_symbol_to_address["sgg::gStaticDrawBuffers"].as<std::uint8_t* const*>(),
		    big::hades2_symbol_to_address.find_mangled(kAddResourceBuffer).as<model_swap::add_resource_function>(),
		};
		const auto result = new_size < 0 || old_size < 0
		                      ? model_swap::result::bad_arguments
		                      : model_swap::grow_static_vertex_buffer(game, effect, static_cast<std::uint64_t>(new_size), static_cast<std::uint64_t>(old_size));
		const bool ok = result == model_swap::result::grown || result == model_swap::result::already_grown;
		if (ok)
		{
			LOG(INFO) << "MelModelSwap: static vertex buffer of shader effect " << effect << " (" << (old_size >> 20) << " MB -> "
			          << (new_size >> 20) << " MB): " << model_swap::describe(result) << ".";
		}
		else
		{
			LOG(ERROR) << "MelModelSwap: static vertex buffer of shader effect " << effect << " not changed: "
			           << model_swap::describe(result) << ".";
		}
		lua_pushboolean(L, ok);
		return 1;
	}

	const luaL_Reg kFunctions[] = {
	    {"granny_animation_create_address", granny_animation_create_address},
	    {"grow_static_vertex_buffer", grow_static_vertex_buffer},
	    {nullptr, nullptr},
	};
} // namespace

void hell2pomegranate::model_swap::register_private_functions()
{
	mod_patches::register_private("model_swap", kFunctions);
}
