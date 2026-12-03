// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/config/config.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once

#include "toml_v2/config_file.hpp"

namespace big::config
{
	extern std::unique_ptr<toml_v2::config_file> general;

	void init_general();
} // namespace big::config
