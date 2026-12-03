// Hell2Pomegranate: finds only the logs that the logger saved itself, so its cleanup can't delete anything else.
// Also helpers that stop truncating writes from following links or losing an old log.
#pragma once

#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// Whether this is a name that the logger makes: MM-DD-YYYY-HH-MM-SS_LogOutput.log, or with -1, -2 and so on before
// .log if that name was already used.
inline bool h2_is_saved_log_name(std::string_view name)
{
	constexpr std::string_view shape = "00-00-0000-00-00-00_LogOutput";
	if (name.size() < shape.size() + 4 || !name.ends_with(".log"))
	{
		return false;
	}
	for (std::size_t i = 0; i < shape.size(); i++)
	{
		if (shape[i] == '0' ? !std::isdigit((unsigned char)name[i]) : name[i] != shape[i])
		{
			return false;
		}
	}
	auto rest = name.substr(shape.size(), name.size() - shape.size() - 4);
	if (rest.empty())
	{
		return true;
	}
	if (rest[0] != '-' || rest.size() < 2 || rest.size() > 5)
	{
		return false;
	}
	for (const char c : rest.substr(1))
	{
		if (!std::isdigit((unsigned char)c))
		{
			return false;
		}
	}
	return true;
}

// Returns the saved logs directly in a folder. It never looks in other folders or follows links, including if the
// folder itself is a link.
inline std::vector<std::filesystem::path> h2_saved_logs(const std::filesystem::path& folder)
{
	std::vector<std::filesystem::path> logs;
	std::error_code ec;
	if (!std::filesystem::is_directory(std::filesystem::symlink_status(folder, ec)) || ec)
	{
		return logs;
	}
	for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
	{
		std::error_code status_ec;
		if (std::filesystem::is_regular_file(it->symlink_status(status_ec)) && !status_ec && h2_is_saved_log_name(it->path().filename().string()))
		{
			logs.push_back(it->path());
		}
	}
	return logs;
}

// Returns this path, or one with -1, -2 and so on before its extension, so that nothing is replaced. It's empty if
// they're all used, or can't be checked.
inline std::filesystem::path h2_unused_path(const std::filesystem::path& path)
{
	for (int number = 0; number < 1000; number++)
	{
		auto next = path;
		if (number)
		{
			next.replace_filename(path.stem().string() + "-" + std::to_string(number) + path.extension().string());
		}
		std::error_code ec;
		const auto status = std::filesystem::symlink_status(next, ec);
		if (status.type() == std::filesystem::file_type::not_found)
		{
			return next;
		}
		if (status.type() == std::filesystem::file_type::none)
		{
			return {};
		}
	}
	return {};
}

// Whether this path is missing or is a regular file that is not a link. Truncating opens must use this first: an
// ofstream follows a link and can change a file outside the Hell2Pomegranate folders.
// On Apple's libc++, symlink_status sets ec to ENOENT for a missing file, so check not_found before ec.
inline bool h2_can_replace_file(const std::filesystem::path& path)
{
	std::error_code ec;
	const auto status = std::filesystem::symlink_status(path, ec);
	if (status.type() == std::filesystem::file_type::not_found)
	{
		return true;
	}
	if (ec || status.type() == std::filesystem::file_type::none)
	{
		return false;
	}
	return status.type() == std::filesystem::file_type::regular;
}

// Where to open a new log. If the current log is still a regular file, the backup move failed, so this returns an
// unused sibling and leaves the old log alone. Empty if the path is a link, a folder, or no safe name remains.
inline std::filesystem::path h2_new_log_path(const std::filesystem::path& current)
{
	std::error_code ec;
	const auto status = std::filesystem::symlink_status(current, ec);
	if (status.type() == std::filesystem::file_type::not_found)
	{
		return current;
	}
	if (ec || status.type() == std::filesystem::file_type::none || status.type() == std::filesystem::file_type::symlink
	    || status.type() == std::filesystem::file_type::directory)
	{
		return {};
	}
	if (status.type() == std::filesystem::file_type::regular)
	{
		return h2_unused_path(current);
	}
	return {};
}
