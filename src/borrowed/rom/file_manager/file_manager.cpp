// h2macos: borrowed from ReturnOfModdingBase src/file_manager/file_manager.cpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#include "file_manager.hpp"

#include <AsyncLogger/Logger.hpp>
#include <stdexcept>
using namespace al;

namespace big
{
	bool file_manager::init(const std::filesystem::path& base_dir)
	{
		m_base_dir = base_dir;
		file_manager::ensure_folder_exists(m_base_dir);

		return true;
	}

	const std::filesystem::path& file_manager::get_base_dir()
	{
		return m_base_dir;
	}

	file file_manager::get_project_file(std::filesystem::path file_path)
	{
		if (file_path.is_absolute())
		{
			throw std::invalid_argument("Project files are relative to the BaseDir, don't use absolute paths!");
		}
		if (file_path.string().contains(".."))
		{
			throw std::invalid_argument(
			    "Relative path traversal is not allowed, refrain from using \"..\" in file paths.");
		}

		return file_manager::ensure_file_can_be_created(m_base_dir / file_path);
	}

	folder file_manager::get_project_folder(std::filesystem::path folder_path)
	{
		if (folder_path.is_absolute())
		{
			throw std::invalid_argument("Project folders are relative to the BaseDir, don't use absolute paths!");
		}
		if (folder_path.string().contains(".."))
		{
			throw std::invalid_argument(
			    "Relative path traversal is not allowed, refrain from using \"..\" in folder paths.");
		}

		return file_manager::ensure_folder_exists(m_base_dir / folder_path);
	}

	std::filesystem::path file_manager::ensure_file_can_be_created(const std::filesystem::path file_path)
	{
		file_manager::ensure_folder_exists(file_path.parent_path());

		return file_path;
	}

	std::filesystem::path file_manager::ensure_folder_exists(const std::filesystem::path folder_path)
	{
		// h2macos: do not follow links. If a file or link is where a folder must be, keep it and stop. Callers must
		// not continue with that path. On Apple's libc++, symlink_status sets ec to ENOENT for a missing path, so
		// check not_found before ec.
		std::error_code ec;
		const auto status = std::filesystem::symlink_status(folder_path, ec);
		if (status.type() == std::filesystem::file_type::not_found)
		{
			std::filesystem::create_directory(folder_path);
			return folder_path;
		}
		if (ec || status.type() == std::filesystem::file_type::none)
		{
			throw std::runtime_error("h2macos cannot check this folder: " + folder_path.string());
		}
		if (status.type() != std::filesystem::file_type::directory)
		{
			LOG(ERROR) << "A file is in the location of a folder that h2macos needs. h2macos did not change it: " << folder_path;
			throw std::runtime_error("A file is in the location of a folder that h2macos needs: " + folder_path.string());
		}

		return folder_path;
	}
} // namespace big
