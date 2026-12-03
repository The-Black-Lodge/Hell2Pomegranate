// Hell2Pomegranate platform seam for ReturnOfModdingBase src/paths/paths.hpp @ 693360501a: same interface, no <windows.h>.
#pragma once

#include <filesystem>

namespace big::paths
{
	extern std::filesystem::path get_main_module_folder();
	extern std::filesystem::path get_project_root_folder();

	extern void init_dump_file_path();
	extern const std::filesystem::path& remove_and_get_dump_file_path();
} // namespace big::paths
