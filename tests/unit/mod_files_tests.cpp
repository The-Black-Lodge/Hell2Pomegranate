// Tests for the rules of the mod file redirect and the model file list (src/seams/hell2pomegranate/mod_files.hpp).
#include "test.hpp"

#include "hell2pomegranate/mod_files.hpp"

#include <map>

using namespace h2test;
using namespace h2_mod_files;
namespace fs = std::filesystem;

TEST("a full mod path is used as it is only if the file is there")
{
	for (const auto& name : special_names())
	{
		const auto root  = new_folder("full path " + name) / "plugins_data";
		const auto local = root.parent_path() / "local";
		const std::vector<std::string> roots{root.string(), "", local.string()};
		write(root / "Me-Mod" / "Axe.gpk", "model");
		write(root / "SW-Mod" / "Test-Mod" / "Test-Mod.pkg", "package");
		write(local / "Me-Local.pkg", "package");
		write(root.parent_path() / "plugins_data2" / "a.pkg", "package");

		const auto check = [&](const fs::path& path) { return check_full_path(path.c_str(), roots); };
		CHECK_FOR(check(root / "Me-Mod" / "Axe.gpk") == full_path_kind::there, name);               // #33
		CHECK_FOR(check(local / "Me-Local.pkg") == full_path_kind::there, name);                    // #117
		CHECK_FOR(check(root / "SW-Mod" / "Test-Mod" / "Test-Mod.pkg") == full_path_kind::there, name);
		CHECK_FOR(check(root / "Test-Mod" / "Test-Mod.pkg") == full_path_kind::missing, name);      // #144: one folder deeper
		CHECK_FOR(check(local / "Other.pkg") == full_path_kind::missing, name);
		CHECK_FOR(check(root.parent_path() / "plugins_data2" / "a.pkg") == full_path_kind::not_mod_path, name);
	}
}

TEST("a path that is not a full mod path is not examined")
{
	const std::vector<std::string> roots{"/p/plugins_data"};
	CHECK(check_full_path(nullptr, roots) == full_path_kind::not_mod_path);
	CHECK(check_full_path("", roots) == full_path_kind::not_mod_path);
	CHECK(check_full_path("Axe.gpk", roots) == full_path_kind::not_mod_path);
	CHECK(check_full_path("GR2/_Optimized//p/plugins_data/Axe.gpk", roots) == full_path_kind::not_mod_path);
	CHECK(check_full_path("/other/a.pkg", roots) == full_path_kind::not_mod_path);
	CHECK(check_full_path("/p/plugins_data/a.pkg", {}) == full_path_kind::not_mod_path);
	CHECK(check_full_path("/p/plugins_data/a.pkg", {""}) == full_path_kind::not_mod_path);
}

TEST("a link to a missing file is a missing mod file")
{
	const auto root = new_folder("broken link");
	fs::create_symlink(root / "gone.pkg", root / "link.pkg");
	CHECK(check_full_path((root / "link.pkg").c_str(), {root.string()}) == full_path_kind::missing);
}

TEST("a mod model file is added to the list only if the list does not have it")
{
	const std::map<std::string, std::string> mods{{"Axe.gpk", "/p/plugins_data/Me-Mod/Axe.gpk"}, {"New.gpk", "/p/plugins_data/Me-Mod/New.gpk"}};
	using names = std::vector<std::string>;
	// The redirect makes the entry of a replaced game file a full path (#145).
	CHECK((names_not_in_list({"/p/plugins_data/Me-Mod/Axe.gpk", "Dagger.gpk"}, mods) == names{"New.gpk"}));
	CHECK((names_not_in_list({"Axe.gpk", "Dagger.gpk"}, mods) == names{"New.gpk"}));
	CHECK((names_not_in_list({"sub/Axe.gpk"}, mods) == names{"New.gpk"}));
	// A part of a name or a folder name is not the same file.
	CHECK((names_not_in_list({"BigAxe.gpk", "Axe.gpk/Other.gpk", "Axe.gpk2"}, mods) == names{"Axe.gpk", "New.gpk"}));
	CHECK((names_not_in_list({}, mods) == names{"Axe.gpk", "New.gpk"}));
	CHECK(names_not_in_list({"Axe.gpk"}, std::map<std::string, std::string>{}).empty());
	// A second pass with the added names adds nothing.
	CHECK(names_not_in_list({"Axe.gpk", "New.gpk"}, mods).empty());
}
