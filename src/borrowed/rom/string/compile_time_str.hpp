// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/string/compile_time_str.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once

namespace big
{
	template<uint32_t hash>
	struct compile_time_helper
	{
		static_assert(hash == -1);
		static constexpr bool print_hash = (hash == -1);
	};

	struct cstxpr_str
	{
		const char* str;
	};
} // namespace big
