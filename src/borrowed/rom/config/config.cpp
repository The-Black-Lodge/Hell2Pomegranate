// h2macos: borrowed from ReturnOfModdingBase src/config/config.cpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#pragma once

#include "config.hpp"

#include <file_manager/file_manager.hpp>
#include <rom/rom.hpp>

namespace big::config
{
	std::unique_ptr<toml_v2::config_file> general = nullptr;

	void init_general()
	{
		general = std::make_unique<toml_v2::config_file>((char*)g_file_manager
		                                                     .get_project_file("config/h2macos-General.cfg") // h2macos: file names people see say h2macos (ADR 0003); upstream: "config/{g_project_name}-{g_project_name}-General.cfg"
		                                                     .get_path()
		                                                     .u8string()
		                                                     .c_str(),
		                                                 true,
		                                                 std::format("{}-{}", rom::g_project_name, rom::g_project_name));
	}
} // namespace big::config
