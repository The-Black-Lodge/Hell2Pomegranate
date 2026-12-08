// The owner GUID rules for plugins_data packages (package_guid.cpp), with made-up mod GUIDs.
#include "test.hpp"

#include "hell2pomegranate/package_guid.hpp"

#include <filesystem>
#include <string>
#include <vector>

using namespace h2test;
using namespace h2_package_guid;

TEST("a manifest that contains the package name passes")
{
	CHECK(manifest_has_owner("Assets: AuthorName-ModName-Main/Textures", "AuthorName-ModName-Main"));
}

TEST("a manifest without the package name fails")
{
	CHECK(!manifest_has_owner("Assets: Something/Else", "AuthorName-ModName-Main"));
	CHECK(!manifest_has_owner("", "AuthorName-ModName-Main"));
}

TEST("an empty package name never matches a manifest")
{
	CHECK(!manifest_has_owner("anything", ""));
}

TEST("a package in a folder named after the mod, with its GUID in the name, passes")
{
	const std::filesystem::path pkg = std::filesystem::path("plugins_data") / "AuthorName-ModName" / "AuthorName-ModName-Main.pkg";
	CHECK(package_name_has_owner(pkg, {"AuthorName-ModName"}));
}

TEST("a package whose name has no loaded mod GUID fails")
{
	const std::filesystem::path pkg = std::filesystem::path("plugins_data") / "AuthorName-ModName" / "AuthorName-ModName-Main.pkg";
	CHECK(!package_name_has_owner(pkg, {"OtherAuthor-OtherMod"}));
	CHECK(!package_name_has_owner(pkg, {}));
}

TEST("a package name without a dash fails")
{
	const std::filesystem::path pkg = std::filesystem::path("plugins_data") / "AuthorName-ModName" / "Main.pkg";
	CHECK(!package_name_has_owner(pkg, {"AuthorName-ModName"}));
}

TEST("a package whose folder does not match its name fails, even with a loaded GUID")
{
	const std::filesystem::path pkg = std::filesystem::path("plugins_data") / "SomeFolder" / "AuthorName-ModName-Main.pkg";
	CHECK(!package_name_has_owner(pkg, {"AuthorName-ModName"}));
}
