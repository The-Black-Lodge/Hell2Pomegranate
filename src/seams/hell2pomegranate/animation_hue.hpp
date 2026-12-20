// Hell2Pomegranate: the hue of an animation in the game's animation table, for the MelSkin known mod patch (#152).
// MelSkin 1.25.0 sets the hue of its laurel cinder animations at fixed addresses in the Windows game. These are the Mac
// equivalents. Research: h2-workspace notes/hell2pomegranate/research/melskin-laurel-hue.md.
#pragma once

#include <cstddef>
#include <cstdint>

namespace hell2pomegranate::animation_hue
{
	// sgg::GameDataManager::sAnimationData, a robin_hood::detail::Table<true, 80, sgg::HashGuid, sgg::AnimationData*>,
	// as the Mac game lays it out (its search is inlined in sgg::GameDataManager::GetData, 0x10019656c-0x100196620).
	struct table
	{
		std::uint64_t hash_multiplier;
		const std::uint8_t* entries; // kEntrySize bytes each: the HashGuid (uint32_t) at +0, the AnimationData* at +8
		const std::uint8_t* info;
		std::uint64_t count;
		std::uint64_t mask;
		std::uint64_t max_count;
		std::uint32_t info_inc;
		std::uint32_t info_hash_shift;
	};
	static_assert(offsetof(table, entries) == 0x08 && offsetof(table, info) == 0x10 && offsetof(table, mask) == 0x20);
	static_assert(offsetof(table, info_inc) == 0x30 && offsetof(table, info_hash_shift) == 0x34);

	constexpr std::size_t kEntrySize = 16;

	// The Hue field of sgg::AnimationData, a float (sgg::SGD_DeserializeAnimationData, 0x1001d7278). Saturation and
	// Value follow it at 0x1ac and 0x1b0.
	constexpr std::size_t kHueOffset = 0x1a8;

	// The AnimationData* for `key`, or nullptr if the table doesn't have it or doesn't look like a robin_hood table.
	void* find(const table* t, std::uint32_t key);

	// The hue in `animation_data`, or nullptr.
	float* hue(void* animation_data);

	// Registers the private functions "animation_hue" (set_animation_hue, get_animation_hue) with mod_patches. Only in
	// the game build (animation_hue_lua.cpp).
	void register_private_functions();
} // namespace hell2pomegranate::animation_hue
