// Hell2Pomegranate platform seam for ReturnOfModdingBase src/paths/paths.cpp @ 693360501a.
//
// Upstream: the main module's folder from GetModuleFileNameW, and the mod root from the rom_modding_root_folder
// environment variable / argument, else <exe folder>/ReturnOfModding. On macOS the default mod root is
// ~/Library/Application Support/Hell2Pomegranate (ADR 0004); the environment variable still overrides it.
#include "paths/paths.hpp"

#include "file_manager/file_manager.hpp"
#include "logger/logger.hpp"
#include "rom/rom.hpp"

#include <cstdlib>
#include <format>
#include <mach-o/dyld.h>

namespace big::paths
{
	std::filesystem::path get_main_module_folder()
	{
		char buf[4096];
		uint32_t size = sizeof(buf);
		if (_NSGetExecutablePath(buf, &size) != 0)
		{
			return {};
		}
		std::error_code ec;
		auto exe = std::filesystem::weakly_canonical(buf, ec);
		return (ec ? std::filesystem::path(buf) : exe).parent_path();
	}

	std::filesystem::path get_project_root_folder()
	{
		std::filesystem::path root_folder;
		if (const char* env = std::getenv("rom_modding_root_folder"); env && *env)
		{
			root_folder = env;
		}
		else
		{
			const char* home = std::getenv("HOME");
			root_folder      = std::filesystem::path(home ? home : "/tmp") / "Library" / "Application Support" / "Hell2Pomegranate";
		}

		std::error_code ec;
		std::filesystem::create_directories(root_folder, ec);
		return root_folder;
	}

	static std::filesystem::path dump_file_path;

	void init_dump_file_path()
	{
		dump_file_path = g_file_manager.get_project_file(std::format("{}_crash{}.dmp", rom::g_project_name, rom::get_instance_id_string())).get_path();
		std::error_code ec;
		std::filesystem::remove(dump_file_path, ec);
	}

	const std::filesystem::path& remove_and_get_dump_file_path()
	{
		std::error_code ec;
		std::filesystem::remove(dump_file_path, ec);
		return dump_file_path;
	}
} // namespace big::paths
