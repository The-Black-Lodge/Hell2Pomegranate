// h2macos: borrowed from ReturnOfModdingBase src/lua/load_module_result.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#pragma once

namespace big
{
	enum class load_module_result
	{
		FILE_MISSING,
		ALREADY_LOADED,
		FAILED_TO_LOAD,
		SUCCESS
	};
} // namespace big
