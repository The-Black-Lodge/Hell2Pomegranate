// Hell2Pomegranate: borrowed from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE), lines
// 2306-2326: the sgg::Obstacle::IsObscuring guard. Some obstacles that mods port from Hades 1 (for example, the
// lights in Zagreus' Journey) have no animation. IsObscuring reads the animation without a check, so the game
// crashes with EXC_BAD_ACCESS at address 0x98. The guard returns false for these obstacles.
#pragma once

#include <cstddef>

namespace h2_obstacle_guard
{
	// sgg::Thing::pAnim. Upstream asserts 0x110 on Windows. The Mac game (build 143476) reads the animation at the
	// same offset: IsObscuring+976 is "ldr x0, [x8, #0x110]", and +1552 is the "ldr x8, [x0, #0x98]" that crashes.
	inline constexpr size_t k_anim_offset = 0x110;

	using is_obscuring_t = bool (*)(void* obstacle, void* thing);

	inline bool has_animation(const void* obstacle)
	{
		return *reinterpret_cast<void* const*>(static_cast<const char*>(obstacle) + k_anim_offset) != nullptr;
	}

	// Calls the game's function only when the obstacle has an animation.
	inline bool is_obscuring(void* obstacle, void* thing, is_obscuring_t original)
	{
		if (!has_animation(obstacle))
		{
			return false;
		}

		return original(obstacle, thing);
	}
} // namespace h2_obstacle_guard
