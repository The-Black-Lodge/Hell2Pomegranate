// Hell2Pomegranate: see animation_hue.hpp.
#include "hell2pomegranate/animation_hue.hpp"

#include <cstring>

namespace hell2pomegranate::animation_hue
{
	namespace
	{
		// More steps than this means that the table is not what we expect. A robin_hood search stops after at most
		// 255 / info_inc steps.
		constexpr int kMaxSteps = 256;

		std::uint32_t key_at(const table& t, std::uint64_t index)
		{
			std::uint32_t key;
			std::memcpy(&key, t.entries + index * kEntrySize, sizeof key);
			return key;
		}

		void* value_at(const table& t, std::uint64_t index)
		{
			void* value;
			std::memcpy(&value, t.entries + index * kEntrySize + 8, sizeof value);
			return value;
		}
	} // namespace

	// The same steps as robin_hood's findIdx, as the game has it in GameDataManager::GetData.
	void* find(const table* t, std::uint32_t key)
	{
		if (!t || !t->entries || !t->info || t->mask == 0 || t->info_inc == 0 || t->info_hash_shift > 31)
		{
			return nullptr;
		}
		std::uint64_t h = t->hash_multiplier * key;
		h ^= h >> 33;
		std::uint32_t info  = t->info_inc + static_cast<std::uint32_t>((h & 0x1f) >> t->info_hash_shift);
		std::uint64_t index = (h >> 5) & t->mask;
		for (int step = 0; step < kMaxSteps; step++)
		{
			if (info == t->info[index] && key_at(*t, index) == key)
			{
				return value_at(*t, index);
			}
			index++;
			info += t->info_inc;
			if (info > t->info[index])
			{
				return nullptr;
			}
		}
		return nullptr;
	}

	float* hue(void* animation_data)
	{
		return animation_data ? reinterpret_cast<float*>(static_cast<std::uint8_t*>(animation_data) + kHueOffset) : nullptr;
	}
} // namespace hell2pomegranate::animation_hue
