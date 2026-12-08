// The owner GUID checks for game.LoadPackages on plugins_data packages (Hell2Modding src/lua_extensions/bindings/hades/data.cpp,
// the LoadPackages override). Pure functions, so the rules can be unit-tested. The Lua wrapper that calls them is in
// src/borrowed/h2m/lua_extensions/bindings/hades/data.cpp.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace h2_package_guid
{
	// True when the package name (the file stem, which starts with the owner mod GUID) is inside the manifest bytes.
	// Hell2Modding's check is a plain byte search, not a parse of the manifest.
	bool manifest_has_owner(std::string_view manifest_bytes, std::string_view stem);

	// True when the package file name has a folder above it with the same name, contains a '-', and contains the GUID of a
	// loaded mod. The folders are checked from the nearest one up to the root, as Hell2Modding does.
	bool package_name_has_owner(const std::filesystem::path& package_path, const std::vector<std::string>& mod_guids);
} // namespace h2_package_guid
