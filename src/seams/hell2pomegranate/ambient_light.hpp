// Hell2Pomegranate: the ambient light of the current map, for the AmbientLightingRando known mod patch (#154).
// AmbientLightingRando 0.0.1 gets and sets the light at fixed addresses in the Windows game. These are the Mac
// equivalents. The offsets in the World are the same as on Windows. Research: h2-workspace
// notes/hell2pomegranate/research/ambient-light.md.
#pragma once

#include <cstddef>

namespace hell2pomegranate::ambient_light
{
	// sgg::World holds the current sgg::Map at 0x80: the game calls Map::Load(world + 0x80) (0x1000762bc).
	constexpr std::size_t kMapOffset = 0x80;

	// sgg::Map: the light that the game draws with (3 floats, then a 4th that the game sets to 0), and the MapData*.
	// Map::Load copies the light from the MapData. sgg::App::Draw reads it from world + 0x90 each frame.
	constexpr std::size_t kLightOffset   = 0x10;
	constexpr std::size_t kMapDataOffset = 0x20;

	// sgg::MapData: the AmbientLightColor of the map file (sgg::MapData::LoadMapData, 0x10018a738).
	constexpr std::size_t kDefaultLightOffset = 0x70;

	// The light of the current map in `world`, or nullptr.
	float* light(void* world);

	// The AmbientLightColor of the current map in `world`, or nullptr if there is no MapData.
	const float* default_light(void* world);

	// A color that the game loaded from a map file is 3 small finite numbers. Anything else means that the layout is
	// not what we expect, so nothing is read or written.
	bool looks_like_color(const float* rgb);

	// Registers the private functions "ambient_light" (get_map_ambient_light, set_map_ambient_light,
	// get_map_default_ambient_light) with mod_patches. Only in the game build (ambient_light_lua.cpp).
	void register_private_functions();
} // namespace hell2pomegranate::ambient_light
