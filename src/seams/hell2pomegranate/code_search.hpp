// Finds a short instruction sequence in game code (#103). Pure, so the unit tests can use it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace h2_code_search
{
	// One arm64 instruction: (word & mask) == value.
	struct insn
	{
		std::uint32_t value;
		std::uint32_t mask = 0xFFFFFFFFu;
	};

	struct result
	{
		int matches        = 0;       // how many times the sequence occurs
		const std::uint32_t* site = nullptr; // code[i + site_index] of the match, when matches == 1
	};

	// Searches code[0 .. count) for the sequence. A probe goes on one instruction of it (site_index). The caller
	// uses the site only when the sequence occurs exactly one time.
	inline result find_unique(const std::uint32_t* code,
	                          std::size_t count,
	                          const insn* sequence,
	                          std::size_t length,
	                          std::size_t site_index)
	{
		result found;
		if (!code || !sequence || length == 0 || site_index >= length || count < length)
		{
			return found;
		}
		for (std::size_t i = 0; i + length <= count; ++i)
		{
			bool same = true;
			for (std::size_t k = 0; k < length; ++k)
			{
				if ((code[i + k] & sequence[k].mask) != sequence[k].value)
				{
					same = false;
					break;
				}
			}
			if (same)
			{
				++found.matches;
				found.site = &code[i + site_index];
			}
		}
		if (found.matches != 1)
		{
			found.site = nullptr;
		}
		return found;
	}

	inline result find_unique(const std::uint32_t* code, std::size_t count, std::initializer_list<insn> sequence, std::size_t site_index)
	{
		return find_unique(code, count, sequence.begin(), sequence.size(), site_index);
	}
} // namespace h2_code_search
