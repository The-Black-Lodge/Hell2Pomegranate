// Hell2Pomegranate: the project folder write warning (#116). See project_writes.hpp.
#include "hell2pomegranate/project_writes.hpp"

#include "logger/logger.hpp" // LOGF, like the other seam files

#include <algorithm>

namespace h2_project_writes
{
	namespace
	{
		// Absolute and normalized, without a read of the disk. absolute() uses the current folder for a relative
		// path. lexically_normal() removes "." and "x/.." parts and does not follow links.
		std::filesystem::path normalized(const std::filesystem::path& path)
		{
			std::error_code ec;
			auto result = std::filesystem::absolute(path, ec);
			if (ec)
			{
				result = path;
			}
			return result.lexically_normal();
		}

		bool same_ascii_no_case(const std::string& a, const std::string& b)
		{
			return std::ranges::equal(a,
			                          b,
			                          [](unsigned char x, unsigned char y)
			                          {
				                          const auto lower = [](unsigned char c)
				                          {
					                          return c >= 'A' && c <= 'Z' ? static_cast<unsigned char>(c + ('a' - 'A')) : c;
				                          };
				                          return lower(x) == lower(y);
			                          });
		}

		std::string to_utf8(const std::filesystem::path& path)
		{
			const auto text = path.u8string();
			return std::string(reinterpret_cast<const char*>(text.c_str()), text.size());
		}
	} // namespace

	bool is_inside(const std::filesystem::path& root, const std::filesystem::path& target)
	{
		if (root.empty() || target.empty())
		{
			return false;
		}

		const auto root_n   = normalized(root);
		const auto target_n = normalized(target);

		auto r = root_n.begin();
		auto t = target_n.begin();
		for (; r != root_n.end(); ++r)
		{
			// A trailing separator gives an empty last part ("a/b/" is "a", "b", ""). It matches anything.
			if (r->empty())
			{
				continue;
			}
			if (t == target_n.end() || !same_ascii_no_case(to_utf8(*r), to_utf8(*t)))
			{
				return false;
			}
			++t;
		}
		return true;
	}

	bool is_write_mode(std::string_view mode)
	{
		return mode.find_first_of("wa+") != std::string_view::npos;
	}

	void tracker::set_projects(std::vector<project> projects)
	{
		std::lock_guard lock(m_mutex);
		m_projects = std::move(projects); // m_warned stays, so a Lua state reload does not repeat the warning
	}

	std::optional<report> tracker::note(const std::filesystem::path& target)
	{
		std::lock_guard lock(m_mutex);
		for (const auto& project : m_projects)
		{
			if (!is_inside(project.root, target))
			{
				continue;
			}
			const bool first = std::ranges::find(m_warned, project.root) == m_warned.end();
			if (first)
			{
				m_warned.push_back(project.root);
			}
			return report{.guid = project.guid, .root = project.root, .first = first};
		}
		return std::nullopt;
	}

	tracker& session_tracker()
	{
		static tracker instance;
		return instance;
	}

	void check(std::string_view operation, const std::string& target)
	{
		const auto found = session_tracker().note(std::filesystem::path(target));
		if (!found)
		{
			return;
		}
		if (found->first)
		{
			LOGF(WARNING,
			     "Dev mode: {} writes into the project folder of the local mod {}: {}. Hell2Pomegranate permits this "
			     "write. Make sure that the mod does not change or delete project files by mistake. Later writes into "
			     "this project folder go to the log at debug level only.",
			     operation,
			     found->guid,
			     target);
		}
		else
		{
			LOGF(DEBUG, "Dev mode: {} writes into the project folder of the local mod {}: {}.", operation, found->guid, target);
		}
	}
} // namespace h2_project_writes
