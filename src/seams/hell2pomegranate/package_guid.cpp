// Hell2Pomegranate: the GUID rules from Hell2Modding src/lua_extensions/bindings/hades/data.cpp (LoadPackages override).
// See package_guid.hpp.
#include "package_guid.hpp"

#include <algorithm>

namespace
{
	std::string to_utf8(const std::filesystem::path& p)
	{
		const auto u8 = p.u8string();
		return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
	}
} // namespace

bool h2_package_guid::manifest_has_owner(std::string_view manifest_bytes, std::string_view stem)
{
	if (stem.empty())
	{
		return false;
	}
	return std::search(manifest_bytes.begin(), manifest_bytes.end(), stem.begin(), stem.end()) != manifest_bytes.end();
}

bool h2_package_guid::package_name_has_owner(const std::filesystem::path& package_path, const std::vector<std::string>& mod_guids)
{
	const std::string stem = to_utf8(package_path.stem());
	if (stem.find('-') == std::string::npos)
	{
		return false;
	}

	std::filesystem::path dir = package_path;
	while (true)
	{
		if (dir == dir.parent_path())
		{
			break;
		}
		if (!dir.has_parent_path())
		{
			break;
		}
		dir = dir.parent_path();

		const std::string dir_stem = to_utf8(dir.stem());
		if (dir_stem.empty() || stem.find(dir_stem) == std::string::npos)
		{
			continue;
		}
		for (const auto& guid : mod_guids)
		{
			if (!guid.empty() && stem.find(guid) != std::string::npos)
			{
				return true;
			}
		}
	}
	return false;
}
