// Hell2Pomegranate integer flag helpers. Lives under borrowed/rom so existing includes keep working.
#pragma once

namespace big::bits
{
	inline void clear_bit(int* address, int pos)
	{
		*address &= ~(1 << pos);
	}

	inline void clear_bits(int* address, int mask)
	{
		*address &= ~mask;
	}

	inline bool has_bit_set(int* address, int pos)
	{
		return (*address & (1 << pos)) != 0;
	}

	template<typename T>
	inline bool has_bits_set(T* address, T mask)
	{
		return (*address & mask) == mask;
	}

	inline bool has_bits_set(int* address, int mask)
	{
		return (*address & mask) == mask;
	}

	inline void set_bit(int* address, int pos)
	{
		*address |= (1 << pos);
	}

	inline void set_bits(int* address, int mask)
	{
		*address |= mask;
	}
} // namespace big::bits
