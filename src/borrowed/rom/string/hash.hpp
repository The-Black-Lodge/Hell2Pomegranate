// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/string/hash.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once

namespace big::string
{
	template<typename... Bases>
	struct overload : Bases...
	{
		using is_transparent = void;
		using Bases::operator()...;
	};

	struct char_pointer_hash
	{
		auto operator()(const char* ptr) const noexcept
		{
			return std::hash<std::string_view>{}(ptr);
		}
	};

	using transparent_string_hash = overload<std::hash<std::string>, std::hash<std::string_view>, char_pointer_hash>;
} // namespace big::string
