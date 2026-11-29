// h2macos: borrowed from ReturnOfModdingBase src/file_manager/folder.cpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
#include "folder.hpp"

#include "file.hpp"

namespace big
{
	folder::folder(const std::filesystem::path& folder_path) :
	    m_folder_path(folder_path)
	{
	}

	file folder::get_file(std::filesystem::path file_path) const
	{
		if (file_path.is_absolute())
		{
			throw std::invalid_argument("folder#get_file requires a relative path.");
		}
		if (file_path.string().contains(".."))
		{
			throw std::invalid_argument(
			    "Relative path traversal is not allowed, refrain from using \"..\" in file paths.");
		}

		return file(m_folder_path / file_path);
	}

	const std::filesystem::path folder::get_path() const
	{
		return m_folder_path;
	}
} // namespace big
