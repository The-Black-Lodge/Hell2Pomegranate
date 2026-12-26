// Hell2Pomegranate: see ambient_light.hpp.
#include "hell2pomegranate/ambient_light.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace hell2pomegranate::ambient_light
{
	namespace
	{
		// Map colors are 0 to 1. A larger limit lets a mod use a bright light, and still stops a value that is not a
		// color.
		constexpr float kMaxComponent = 16.0f;
	} // namespace

	float* light(void* world)
	{
		return world ? reinterpret_cast<float*>(static_cast<std::uint8_t*>(world) + kMapOffset + kLightOffset) : nullptr;
	}

	const float* default_light(void* world)
	{
		if (!world)
		{
			return nullptr;
		}
		const std::uint8_t* map_data = nullptr;
		std::memcpy(&map_data, static_cast<std::uint8_t*>(world) + kMapOffset + kMapDataOffset, sizeof map_data);
		return map_data ? reinterpret_cast<const float*>(map_data + kDefaultLightOffset) : nullptr;
	}

	bool looks_like_color(const float* rgb)
	{
		if (!rgb)
		{
			return false;
		}
		for (int i = 0; i < 3; i++)
		{
			if (!std::isfinite(rgb[i]) || std::fabs(rgb[i]) > kMaxComponent)
			{
				return false;
			}
		}
		return true;
	}
} // namespace hell2pomegranate::ambient_light
