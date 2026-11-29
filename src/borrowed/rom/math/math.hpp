// h2macos: borrowed from ReturnOfModdingBase src/math/math.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#pragma once
#include "pointers.hpp"

namespace big::math
{
	inline float deg_to_rad(float deg)
	{
		double radian = (3.14159265359 / 180) * deg;
		return (float)radian;
	}
} // namespace big::math
