#include "file.hpp"

#include "file_manager/file_manager.hpp"
#include "hell2pomegranate/saved_logs.hpp"

#include <stdexcept>

namespace big
{
	namespace
	{
		std::filesystem::path resolve_sibling_or_absolute(const std::filesystem::path& from, std::filesystem::path to)
		{
			if (to.is_relative())
			{
				to = from.parent_path() / to;
			}
			return to;
		}
	}

	file::file(const std::filesystem::path& file_path) :
	    m_file_path(file_path)
	{
	}

	void file::operator=(const file& other)
	{
		m_file_path = other.m_file_path;
	}

	file::operator std::filesystem::path()
	{
		return m_file_path;
	}

	file::operator std::filesystem::path&()
	{
		return m_file_path;
	}

	bool file::exists() const
	{
		return std::filesystem::exists(m_file_path);
	}

	const std::filesystem::path file::get_path() const
	{
		return m_file_path;
	}

	file file::copy(const std::filesystem::path& new_path)
	{
		auto destination = resolve_sibling_or_absolute(m_file_path, new_path);
		file_manager::ensure_file_can_be_created(destination);

		if (!std::filesystem::exists(m_file_path))
		{
			return {destination};
		}

		const auto unused = h2_unused_path(destination);
		if (unused.empty())
		{
			throw std::runtime_error("Hell2Pomegranate cannot find an unused file name");
		}
		destination = unused;
		std::filesystem::copy_file(m_file_path, destination);
		return {destination};
	}

	file file::move(std::filesystem::path new_path)
	{
		new_path = resolve_sibling_or_absolute(m_file_path, new_path);
		file_manager::ensure_file_can_be_created(new_path);

		if (!std::filesystem::exists(m_file_path))
		{
			return {new_path};
		}

		// Never replace an existing file or follow a link at the destination.
		const auto unused = h2_unused_path(new_path);
		if (unused.empty())
		{
			throw std::runtime_error("Hell2Pomegranate cannot find an unused file name");
		}
		new_path = unused;
		std::filesystem::rename(m_file_path, new_path);
		return {new_path};
	}
} // namespace big
