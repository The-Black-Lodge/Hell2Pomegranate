// The local mod scan rules (#107) and the lovely folder rules (#108), pure functions from local_mods.cpp.
#include "test.hpp"

#include "hell2pomegranate/local_mods.hpp"
#include "hell2pomegranate/mod_path.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace h2test;
using namespace h2_local_mods;

static const std::string VALID_TOML = R"([package]
namespace = "AuthorName"
name = "ModName"
versionNumber = "1.2.3"
description = "A mod"

[[build.copy]]
source = "plugins"
target = "./plugins"
)";

TEST("home expansion")
{
	const auto home = home_folder();
	CHECK(!home.empty());

	CHECK(expand_home("~") == home);
	CHECK(expand_home("~/repos") == home / "repos");
	// A "~" elsewhere is a normal character.
	CHECK(expand_home("a~/b").string().find('~') != std::string::npos);
	CHECK(expand_home("/absolute") == std::filesystem::path("/absolute"));
	// A leading ~ that is not "~" or "~/" stays untouched.
	CHECK(expand_home("~otheruser/x") == std::filesystem::path("~otheruser/x"));
}

TEST("the path list splits on semicolons and trims")
{
	const auto parts = split_path_list("~/repos; ~/other repos/MyMod ;/abs");
	CHECK(parts.size() == 3);
	CHECK(parts[0] == std::filesystem::path("~/repos"));
	CHECK(parts[1] == std::filesystem::path("~/other repos/MyMod"));
	CHECK(parts[2] == std::filesystem::path("/abs"));

	CHECK(split_path_list("").empty());
	CHECK(split_path_list(" ; ; ").empty());
}

TEST("only absolute paths are searchable")
{
	CHECK(is_searchable(std::filesystem::path("/abs/path")));
	CHECK(!is_searchable(std::filesystem::path("relative")));
}

TEST("the exclude list covers subfolders")
{
	const std::vector<std::filesystem::path> excludes{ "/home/dev" };
	CHECK(is_excluded("/home/dev", excludes));
	CHECK(is_excluded("/home/dev/mod", excludes));
	CHECK(!is_excluded("/home/dev2/mod", excludes));
	CHECK(!is_excluded("/home/other", excludes));
}
static local_mod parse_fixture(const std::filesystem::path& folder, const std::string& toml_text, std::string& problem)
{
	local_mod mod;
	write(folder / "thunderstore.toml", toml_text);
	parse_thunderstore_toml(folder / "thunderstore.toml", mod, problem);
	return mod;
}

TEST("a valid thunderstore.toml gives the manifest fields")
{
	const auto folder = new_folder("valid-mod");
	std::string problem;
	const auto mod = parse_fixture(folder, VALID_TOML, problem);

	CHECK(problem.empty());
	CHECK(mod.guid == "AuthorName-ModName");
	CHECK(mod.module_info.m_guid == "AuthorName-ModName");
	CHECK(mod.module_info.m_manifest.version_number == "1.2.3");
	CHECK(mod.module_info.m_manifest.description == "A mod");
	CHECK(mod.copy_entries.size() == 1);
	CHECK(mod.copy_entries[0].target == "./plugins");
}

TEST("dependencies join into the AuthorName-ModName-version shape")
{
	const auto folder = new_folder("deps-mod");
	std::string problem;
	const auto mod = parse_fixture(folder,
	                               VALID_TOML + "\n[package.dependencies]\nBepInEx-BepInExPack = \"5.4.2303\"\n", problem);

	bool found = false;
	for (const auto& dep : mod.module_info.m_manifest.dependencies)
	{
		if (dep == "BepInEx-BepInExPack-5.4.2303")
		{
			found = true;
		}
	}
	CHECK(found);
}

TEST("a broken toml file reports a problem")
{
	const auto folder = new_folder("broken-mod");
	std::string problem;
	const auto mod    = parse_fixture(folder, "[package\nthis is not toml", problem);
	CHECK(!problem.empty());
	CHECK(mod.guid.empty());
}

TEST("a missing namespace or name reports a problem")
{
	std::string problem;
	parse_fixture(new_folder("no-namespace"),
	              "[package]\nname = \"ModName\"\n",
	              problem);
	CHECK(!problem.empty());

	problem.clear();
	parse_fixture(new_folder("no-name"),
	              "[package]\nnamespace = \"AuthorName\"\n",
	              problem);
	CHECK(!problem.empty());
}
TEST("the scripts folder rules")
{
	std::string target;
	const auto root = new_folder("scripts-rules");

	// The "./plugins" entry wins.
	std::vector<copy_entry> entries{
	    { "src", "./" },
	    { "plugins", "./plugins" },
	};
	CHECK(find_scripts_dir(root, entries, target) == root / "plugins");
	CHECK(target == "./plugins");

	// Without "./plugins", the "./" entry that has main.lua wins, even when it is not first.
	entries = { { "other", "./" }, { "src", "./" } };
	write(root / "src" / "main.lua", "");
	CHECK(find_scripts_dir(root, entries, target) == root / "src");

	// Without main.lua anywhere, the first "./" entry is used.
	entries = { { "other", "./" } };
	CHECK(find_scripts_dir(root, entries, target) == root / "other");

	// No "./" or "./plugins" entry: nothing.
	entries = { { "data", "./plugins_data" } };
	CHECK(find_scripts_dir(root, entries, target).empty());
}

TEST("the data folder rules")
{
	const auto root = new_folder("data-rules");
	std::vector<copy_entry> entries{
	    { "plugins", "./plugins" },
	    { "data", "./plugins_data" },
	};
	CHECK(find_data_dir(root, entries) == root / "data");

	entries = { { "plugins", "./plugins" } };
	CHECK(find_data_dir(root, entries).empty());
}

TEST("the lovely folder rules (#108)")
{
	std::string warning;
	const auto root    = new_folder("lovely-rules");
	const auto scripts = root / "plugins";
	write(scripts / "lovely" / "patch.toml", "");

	// A "lovely" folder inside the scripts folder: lovely-lib gets its parent.
	const auto dirs1 = find_lovely_dirs(scripts, root, {}, warning);
	CHECK(dirs1.size() == 1);
	CHECK(dirs1[0] == scripts);
	CHECK(warning.empty());

	// A "./lovely" copy entry whose source is named "lovely" is usable.
	write(root / "src" / "lovely" / "patch.toml", "");
	const auto dirs2 = find_lovely_dirs(scripts, root, { { "src/lovely", "./lovely" } }, warning);
	CHECK(dirs2.size() == 2);
	CHECK(dirs2.back() == root / "src");

	// A "./lovely" entry whose source is not named "lovely" is a warning, not a folder (the accepted limit).
	write(root / "src" / "patches" / "patch.toml", "");
	const auto dirs3 = find_lovely_dirs(scripts, root, { { "src/patches", "./lovely" } }, warning);
	CHECK(dirs3.size() == 1);
	CHECK(!warning.empty());
}

// Builds a mod project folder in the search root: the toml file, a scripts folder with main.lua.
static void make_mod(const std::filesystem::path& search_root,
                     const std::string& name,
                     const std::string& namespace_ = "AuthorName")
{
	const auto folder = search_root / name;
	write(folder / "thunderstore.toml",
	      "[package]\nnamespace = \"" + namespace_ + "\"\nname = \"" + name + "\"\nversionNumber = \"1.0.0\"\n"
	      + "\n[[build.copy]]\nsource = \"plugins\"\ntarget = \"./plugins\"\n");
	write(folder / "plugins" / "main.lua", "");
}

TEST("the scan finds mods, skips bad ones, and sorts by mod ID")
{
	const auto root = new_folder("scan");

	make_mod(root, "AlphaMod");
	make_mod(root, "BetaMod", "OtherName");

	// No main.lua: skipped.
	write(root / "NoLua" / "thunderstore.toml", "[package]\nnamespace = \"A\"\nname = \"NoLua\"\n");
	write(root / "NoLua" / "plugins" / "other.txt", "");

	// Broken toml: skipped.
	write(root / "Broken" / "thunderstore.toml", "[package\nnot toml");

	// No namespace: skipped.
	write(root / "NoNamespace" / "thunderstore.toml", "[package]\nname = \"X\"\n");

	const auto mods = scan_local_mods({ root }, {});
	CHECK(mods.size() == 2);
	if (mods.size() == 2)
	{
		CHECK(mods[0].guid == "AuthorName-AlphaMod");
		CHECK(mods[1].guid == "OtherName-BetaMod");
		CHECK(mods[0].scripts_dir == root / "AlphaMod" / "plugins");
	}
}

TEST("the scan skips the excluded folders")
{
	const auto root = new_folder("scan-exclude");
	make_mod(root, "HiddenMod");

	const auto mods = scan_local_mods({ root }, { root / "HiddenMod" });
	CHECK(mods.empty());
}

TEST("the scan skips symlinked folders")
{
	const auto root = new_folder("scan-link");
	make_mod(root, "RealMod");
	std::error_code ec;
	std::filesystem::create_symlink(root / "RealMod", root / "LinkedMod", ec);
	if (ec)
	{
		return; // the platform refused the link; nothing to check here.
	}

	const auto mods = scan_local_mods({ root }, {});
	for (const auto& mod : mods)
	{
		CHECK(mod.root != root / "LinkedMod");
	}
}

TEST("the scan skips a folder that it cannot read and finds the other mods (#113)")
{
	const auto root = new_folder("scan-locked");
	make_mod(root, "AlphaMod");
	make_mod(root, "LockedMod");
	make_mod(root, "ZetaMod");

	// Permission 000: the scan cannot open the folder. The scan writes a log line, skips the folder, and does not
	// throw. The folders before and after it still load.
	std::error_code ec;
	std::filesystem::permissions(root / "LockedMod", std::filesystem::perms::none, std::filesystem::perm_options::replace, ec);
	if (ec)
	{
		return; // the platform refused the mode change; nothing to check here.
	}

	const auto mods = scan_local_mods({ root }, {});

	// Restore the mode first, so the test folder can be cleaned up even when a check fails.
	std::filesystem::permissions(root / "LockedMod", std::filesystem::perms::owner_all, std::filesystem::perm_options::replace, ec);

	CHECK(mods.size() == 2);
	if (mods.size() == 2)
	{
		CHECK(mods[0].guid == "AuthorName-AlphaMod");
		CHECK(mods[1].guid == "AuthorName-ZetaMod");
	}
}

TEST("the scan reads nothing into a read-only project folder")
{
	const auto root = new_folder("scan-readonly");
	make_mod(root, "ReadOnlyMod");

	// The folder listing before the scan, so the test can check that the scan wrote nothing (the review fix).
	std::vector<std::string> listing_before;
	for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "ReadOnlyMod"))
	{
		listing_before.push_back(entry.path().string());
	}
	std::sort(listing_before.begin(), listing_before.end()); // a stable order, so the compare holds

	std::error_code ec;
	std::filesystem::permissions(root / "ReadOnlyMod", std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
	                             std::filesystem::perm_options::replace);

	const auto mods = scan_local_mods({ root }, {});
	CHECK(mods.size() == 1);

	std::vector<std::string> listing_after;
	for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "ReadOnlyMod"))
	{
		listing_after.push_back(entry.path().string());
	}
	std::sort(listing_after.begin(), listing_after.end());
	CHECK(listing_before == listing_after); // the scan wrote nothing into the project folder

	// Give the folder back its write bit, so the test folder can be removed afterwards.
	std::filesystem::permissions(root / "ReadOnlyMod", std::filesystem::perms::owner_write, std::filesystem::perm_options::add);
}

TEST("the watch snapshot and compare rules")
{
	const auto root = new_folder("watch");
	write(root / "main.lua", "local a = 1");
	write(root / "lovely" / "patch.toml", "");

	auto before = snapshot_local_mod_watch({ root });
	CHECK(before.problem.empty());
	CHECK(before.files.size() == 2);

	// Nothing changed.
	auto after = snapshot_local_mod_watch({ root });
	bool lua_changed  = true;
	bool lovely_changed = true;
	std::vector<std::string> changed;
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(!lua_changed);
	CHECK(!lovely_changed);
	CHECK(changed.empty());

	// A .lua change: lua_changed only. The "before" snapshot above is still the pre-change one.
	write(root / "main.lua", "local a = 2");
	after = snapshot_local_mod_watch({ root });
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(lua_changed);
	CHECK(!lovely_changed);

	// A lovely.toml change: lovely_changed only.
	write(root / "lovely" / "patch.toml", "[target.x]\n");
	after = snapshot_local_mod_watch({ root });
	before = after;
	write(root / "lovely" / "patch.toml", "[target.y]\n");
	after = snapshot_local_mod_watch({ root });
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(!lua_changed);
	CHECK(lovely_changed);
}

TEST("a new file in a watched folder counts as a change")
{
	const auto root = new_folder("watch-new");
	write(root / "main.lua", "");

	auto before = snapshot_local_mod_watch({ root });
	write(root / "extra.lua", "");
	auto after = snapshot_local_mod_watch({ root });

	bool lua_changed     = false;
	bool lovely_changed  = false;
	std::vector<std::string> changed;
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(lua_changed);
}

TEST("a missing watched folder is a problem, not a crash")
{
	const auto missing = new_folder("watch-missing") / "gone";
	const auto before  = snapshot_local_mod_watch({ missing });
	CHECK(!before.problem.empty());

	auto after  = snapshot_local_mod_watch({ missing });
	bool l      = false;
	bool lv     = false;
	std::vector<std::string> names;
	CHECK(!compare_local_mod_watch(before, after, l, lv, names));
}

TEST("the mod folder ID rules")
{
	CHECK(is_valid_mod_guid("AuthorName-ModName"));
	CHECK(!is_valid_mod_guid("NoDash"));
	CHECK(!is_valid_mod_guid("two-dashes-here"));
	CHECK(!is_valid_mod_guid("-LeadingDash"));
	CHECK(!is_valid_mod_guid("TrailingDash-"));
}

TEST("the replace rule returns the installed IDs the local mods take")
{
	const auto root = new_folder("replace");
	make_mod(root, "SameMod");

	local_mod same;
	same.guid = "AuthorName-SameMod";
	CHECK(replaced_installed_guids({ "AuthorName-SameMod", "Other-Mod" }, { same }) ==
	      std::vector<std::string>{ "AuthorName-SameMod" });

	CHECK(replaced_installed_guids({ "Other-Mod" }, { same }).empty());
	CHECK(replaced_installed_guids({}, { same }).empty());
}

TEST("the loader merge replaces an installed mod and joins a new ID")
{
	std::map<std::string, big::module_info> module_map;

	big::module_info installed;
	installed.m_guid              = "AuthorName-SameMod";
	installed.m_guid_with_version = "AuthorName-SameMod-1.0.0";
	module_map["AuthorName-SameMod"] = installed;

	big::module_info other;
	other.m_guid = "Other-Mod";
	module_map["Other-Mod"]     = other;

	local_mod local;
	local.guid                             = "AuthorName-SameMod";
	local.module_info.m_guid               = "AuthorName-SameMod";
	local.module_info.m_guid_with_version  = "AuthorName-SameMod-2.0.0";

	local_mod fresh;
	fresh.guid                             = "Fresh-Mod";
	fresh.module_info.m_guid               = "Fresh-Mod";
	fresh.module_info.m_guid_with_version  = "Fresh-Mod-1.0.0";

	// The merge is the step the loader runs (lua_manager.cpp load_local_mods), pure so this checks it without the game.
	const auto replaced = merge_local_mods_into_module_map(module_map, { local, fresh });
	CHECK(replaced == std::vector<std::string>{ "AuthorName-SameMod" });
	CHECK(module_map["AuthorName-SameMod"].m_guid_with_version == "AuthorName-SameMod-2.0.0"); // the local mod wins
	CHECK(module_map["Other-Mod"].m_guid == "Other-Mod");                                      // the installed mod stays
	CHECK(module_map.contains("Fresh-Mod"));                                                   // the new ID joins the map
}

TEST("the merge records the replaced installed version (#111)")
{
	std::map<std::string, big::module_info> module_map;

	big::module_info installed;
	installed.m_guid                           = "AuthorName-SameMod";
	installed.m_manifest.version_number        = "1.0.0";
	module_map["AuthorName-SameMod"] = installed;

	local_mod local;
	local.guid                             = "AuthorName-SameMod";
	local.module_info.m_guid               = "AuthorName-SameMod";
	local.module_info.m_project_root       = "/dev/AuthorName-SameMod";
	local.module_info.m_manifest.version_number = "2.0.0";

	local_mod fresh;
	fresh.guid                             = "Fresh-Mod";
	fresh.module_info.m_guid               = "Fresh-Mod";
	fresh.module_info.m_project_root       = "/dev/Fresh-Mod";

	merge_local_mods_into_module_map(module_map, { local, fresh });

	// The replaced version comes from the installed manifest, not from the local one (#111).
	CHECK(module_map["AuthorName-SameMod"].m_replaced_version == "1.0.0");
	CHECK(module_map["AuthorName-SameMod"].m_manifest.version_number == "2.0.0");
	// A new ID replaces nothing, so it has no replaced version.
	CHECK(module_map["Fresh-Mod"].m_replaced_version.empty());
	// The project root and the local flag survive the merge.
	CHECK(is_local_mod(module_map["AuthorName-SameMod"]));
	CHECK(is_local_mod(module_map["Fresh-Mod"]));
}

TEST("the scan records the project root and the lovely folders on the module info (#111)")
{
	const auto root = new_folder("dev-info");
	make_mod(root, "DevMod");
	write(root / "DevMod" / "plugins" / "lovely" / "patch.toml", "");

	const auto mods = scan_local_mods({ root }, {});
	CHECK(mods.size() == 1);
	if (mods.size() == 1)
	{
		// take_project_folder fills the dev fields on the module info the loader merges into the map.
		CHECK(mods[0].module_info.m_project_root == root / "DevMod");
		CHECK(mods[0].module_info.m_lovely_dirs.size() == 1);
		CHECK(mods[0].module_info.m_lovely_dirs[0] == root / "DevMod" / "plugins");
		CHECK(is_local_mod(mods[0].module_info));
	}

	// An installed mod has no project root, so is_local_mod is false.
	big::module_info installed;
	installed.m_guid = "AuthorName-DevMod";
	CHECK(!is_local_mod(installed));
}

TEST("the skip list matches installed folder names case-insensitively")
{
	const auto plugins = new_folder("skip-list") / "plugins";
	std::error_code ec;
	std::filesystem::create_directories(plugins / "NikkelM-Cosmetics_API", ec);
	std::filesystem::create_directories(plugins / "other-mod", ec);
	write(plugins / "not-a-folder.txt", "");

	local_mod cosmetics;
	cosmetics.guid = "NikkelM-Cosmetics_API"; // the toml keeps its own case
	local_mod other;
	other.guid = "OTHER-mod";

	// A local ID in a different case matches the installed folder name (the review fix: the old code kept the
	// original case, so the skip list stayed empty). The result keeps the folder name and is sorted.
	const std::vector<std::string> expected{ "NikkelM-Cosmetics_API", "other-mod" };
	CHECK(replaced_installed_folder_names(plugins, { cosmetics, other }) == expected);

	// No local mods: nothing to skip, even with folders in the list.
	CHECK(replaced_installed_folder_names(plugins, {}).empty());
}

TEST("the skip list is empty when the plugins folder cannot be read")
{
	local_mod mod;
	mod.guid = "AuthorName-Mod";

	// The old code threw here and stopped the start (the review fix). A missing folder gives an empty list.
	CHECK(replaced_installed_folder_names(new_folder("skip-missing") / "gone", { mod }).empty());
}

TEST("a scripts folder with only lovely.toml is a lovely folder")
{
	const auto root    = new_folder("lovely-toml");
	const auto scripts = root / "plugins";
	write(scripts / "lovely.toml", "[target.x]\n");
	std::string warning;

	// lovely-lib reads the lovely.toml from the folder it gets, so the scripts folder is passed (the review fix:
	// the old code needed a lovely/ subfolder, so this mod loaded without its patches).
	const auto dirs = find_lovely_dirs(scripts, root, {}, warning);
	CHECK(dirs.size() == 1);
	CHECK(dirs[0] == scripts);
	CHECK(warning.empty());

	// A linked lovely.toml does not count: the scan never reads through a link.
	std::filesystem::remove(scripts / "lovely.toml");
	const auto other = new_folder("lovely-toml-target");
	write(other / "real.toml", "[target.x]\n");
	std::error_code ec;
	std::filesystem::create_symlink(other / "real.toml", scripts / "lovely.toml", ec);
	if (!ec)
	{
		CHECK(find_lovely_dirs(scripts, root, {}, warning).empty());
	}
}

TEST("the watch targets cover a lovely folder outside the scripts folder")
{
	const auto root    = new_folder("watch-lovely-folder");
	const auto scripts = root / "plugins";
	write(scripts / "main.lua", "");
	write(root / "src" / "lovely" / "patch.toml", "[target.x]\n");

	// The watch targets come from the seam: the scripts folder, and only <dir>/lovely and <dir>/lovely.toml for
	// the patch folders outside it (the review pass 2 fix).
	const auto targets = watch_targets_for_mod(scripts, { root / "src" });
	const std::vector<std::filesystem::path> expected_folders{ scripts };
	const std::vector<std::filesystem::path> expected_patch_paths{ root / "src" / "lovely", root / "src" / "lovely.toml" };
	CHECK(targets.folders == expected_folders);
	CHECK(targets.patch_paths == expected_patch_paths);

	auto before = snapshot_local_mod_watch(targets);
	CHECK(before.problem.empty());

	write(root / "src" / "lovely" / "patch.toml", "[target.y]\n");
	auto after = snapshot_local_mod_watch(targets);
	bool lua_changed     = false;
	bool lovely_changed  = false;
	std::vector<std::string> changed;
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(!lua_changed);
	CHECK(lovely_changed);
}

TEST("the watch targets skip the rest of the project")
{
	const auto root    = new_folder("watch-project-root");
	const auto scripts = root / "plugins";
	write(scripts / "main.lua", "");
	// The zannc-Droppable_Gods layout: a ./lovely copy entry with the source "lovely" at the package root. The
	// lovely scan stores the parent folder, so the watcher must not read the whole project (the review pass 2 fix).
	write(root / "lovely" / "patch.toml", "");
	write(root / "lovely.toml", "");
	write(root / "notes.txt", "");
	write(root / "build" / "output.lua", "");
	write(root / "node_modules" / "pkg" / "index.lua", "");

	const auto targets = watch_targets_for_mod(scripts, { root });
	const std::vector<std::filesystem::path> expected_folders{ scripts };
	const std::vector<std::filesystem::path> expected_patch_paths{ root / "lovely", root / "lovely.toml" };
	CHECK(targets.folders == expected_folders);
	CHECK(targets.patch_paths == expected_patch_paths);

	auto before = snapshot_local_mod_watch(targets);
	CHECK(before.problem.empty());
	// main.lua, patch.toml, and lovely.toml only. The .txt file and the .lua files outside the patch folders do
	// not join, so they do not start a reload and do not cost a read on every snapshot.
	CHECK(before.files.size() == 3);

	write(root / "build" / "output.lua", "local a = 1");
	write(root / "notes.txt", "x");
	auto after = snapshot_local_mod_watch(targets);
	bool lua_changed     = false;
	bool lovely_changed  = false;
	std::vector<std::string> changed;
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(!lua_changed);
	CHECK(!lovely_changed);

	// The two patch locations still rebuild.
	write(root / "lovely" / "patch.toml", "[target.y]\n");
	write(root / "lovely.toml", "[target.z]\n");
	after = snapshot_local_mod_watch(targets);
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(!lua_changed);
	CHECK(lovely_changed);
}

TEST("the watch targets do not repeat the scripts folder")
{
	const auto root    = new_folder("watch-scripts-lovely");
	const auto scripts = root / "plugins";
	write(scripts / "main.lua", "");
	write(scripts / "lovely.toml", "");

	// The location 1 rule gives the scripts folder itself. The folder watch already covers it.
	const auto targets = watch_targets_for_mod(scripts, { scripts });
	CHECK(targets.folders.size() == 1);
	CHECK(targets.patch_paths.empty());
}

TEST("a deleted patch file is a change, not a problem")
{
	const auto root    = new_folder("watch-removed-patch");
	const auto scripts = root / "plugins";
	write(scripts / "main.lua", "");
	write(root / "lovely.toml", "[target.x]\n");

	const auto targets = watch_targets_for_mod(scripts, { root });
	const auto before  = snapshot_local_mod_watch(targets);
	CHECK(before.problem.empty());

	std::filesystem::remove(root / "lovely.toml");
	const auto after = snapshot_local_mod_watch(targets);
	CHECK(after.problem.empty());

	bool lua_changed    = false;
	bool lovely_changed = false;
	std::vector<std::string> changed;
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(!lua_changed);
	CHECK(lovely_changed);
}

TEST("a patch file added after the start is a change")
{
	const auto root    = new_folder("watch-add-patch");
	const auto scripts = root / "plugins";
	write(scripts / "main.lua", "");
	write(root / "lovely" / "a.toml", "");

	// lovely.toml does not exist at the start, but it is still a watch target.
	const auto targets = watch_targets_for_mod(scripts, { root });
	const auto before  = snapshot_local_mod_watch(targets);
	CHECK(before.problem.empty());
	CHECK(before.files.size() == 2);

	write(root / "lovely.toml", "[target.x]\n");
	const auto after = snapshot_local_mod_watch(targets);
	bool lua_changed    = false;
	bool lovely_changed = false;
	std::vector<std::string> changed;
	CHECK(compare_local_mod_watch(before, after, lua_changed, lovely_changed, changed));
	CHECK(lovely_changed);
}

TEST("a linked patch path is not watched")
{
	const auto root    = new_folder("watch-linked-patch");
	const auto scripts = root / "plugins";
	write(scripts / "main.lua", "");
	write(root / "real" / "lovely.toml", "");
	write(root / "real" / "lovely" / "a.toml", "");

	std::error_code ec;
	std::filesystem::create_symlink(root / "real" / "lovely.toml", root / "lovely.toml", ec);
	if (ec)
	{
		return; // the platform refused the link; nothing to check here.
	}
	std::filesystem::create_directory_symlink(root / "real" / "lovely", root / "lovely", ec);
	if (ec)
	{
		return;
	}

	const auto targets = watch_targets_for_mod(scripts, { root });
	const auto watch   = snapshot_local_mod_watch(targets);
	CHECK(watch.problem.empty());
	CHECK(watch.files.size() == 1); // main.lua only
}

TEST("a watched folder that cannot be read is a problem, not an empty folder")
{
	const auto root = new_folder("watch-permission");
	write(root / "main.lua", "");
	write(root / "sub" / "extra.lua", "");

	const auto before = snapshot_local_mod_watch({ root });
	CHECK(before.problem.empty());
	CHECK(before.files.size() == 2);

	// Permission 000 (#113): the folder cannot be opened. The old code used skip_permission_denied, so the
	// snapshot read as empty and the watcher queued a reload of a mod it never read.
	std::error_code ec;
	std::filesystem::permissions(root, std::filesystem::perms::none, std::filesystem::perm_options::replace, ec);
	if (ec)
	{
		return; // the platform refused the mode change; nothing to check here.
	}

	const auto after = snapshot_local_mod_watch({ root });
	CHECK(!after.problem.empty());
	CHECK(after.files.empty());

	bool lua_changed    = false;
	bool lovely_changed = false;
	std::vector<std::string> names;
	CHECK(!compare_local_mod_watch(before, after, lua_changed, lovely_changed, names));

	// Restore the mode first, so the test folder can be cleaned up.
	std::filesystem::permissions(root, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace, ec);
}

TEST("a missing scripts folder is still a problem")
{
	const auto root    = new_folder("watch-missing-scripts");
	const auto targets = watch_targets_for_mod(root / "gone", { root });
	const auto watch   = snapshot_local_mod_watch(targets);
	CHECK(!watch.problem.empty());
}

TEST("only the newest watcher generation is current")
{
	const auto first = start_watcher_generation();
	CHECK(is_current_watcher_generation(first));

	const auto second = start_watcher_generation();
	CHECK(second != first);
	CHECK(!is_current_watcher_generation(first));
	CHECK(is_current_watcher_generation(second));
}

TEST("the session scan runs one time")
{
	reset_session_local_mods();
	const auto root = new_folder("session-scan");

	CHECK(session_local_mods({ root }, {}).empty());

	// A project added after the session scan does not join this session: the cached result stays (the review
	// fix: the lovely init and the loader share one scan, and the rebuild does not scan the folders again).
	make_mod(root, "LaterMod");
	CHECK(session_local_mods({ root }, {}).empty());

	reset_session_local_mods();
}

TEST("the mod menu label adds the [local] tag (#111)")
{
	CHECK(mod_menu_label("AuthorName-ModName", false) == "AuthorName-ModName");
	CHECK(mod_menu_label("AuthorName-ModName", true) == "AuthorName-ModName [local]");
}

TEST("the crash mod line marks local mods and errors (#111)")
{
	CHECK(crash_mod_line("Author-Mod", "1.0.0", 0, false) == "Author-Mod 1.0.0");
	CHECK(crash_mod_line("Author-Mod", "1.0.0", 0, true) == "Author-Mod 1.0.0 [local]");
	CHECK(crash_mod_line("Author-Mod", "1.0.0", 2, false) == "Author-Mod 1.0.0 (2 errors)");
	CHECK(crash_mod_line("Author-Mod", "1.0.0", 2, true) == "Author-Mod 1.0.0 [local] (2 errors)");
}

// ---- The dev data folder rules (#109) ----

TEST("the dev data folder is dev_data_root/<guid>")
{
	CHECK(dev_data_folder("/root", "Author-Mod") == std::filesystem::path("/root/Author-Mod"));
	CHECK(dev_data_folder(std::filesystem::path{}, "Author-Mod") == std::filesystem::path("Author-Mod"));
}

TEST("a replaced mod gets a copy of its installed data (#109)")
{
	const auto root     = new_folder("dev-data-copy");
	const auto plugins  = root / "plugins_data";
	write(plugins / "Author-Mod" / "data.sjson", "{}");
	write(plugins / "Author-Mod" / "sub" / "extra.txt", "x");
	const auto dev_root = root / "dev_data";
	std::string problem;

	const auto result = ensure_dev_data_folder(plugins / "Author-Mod", dev_root, "Author-Mod", problem);

	CHECK(result == dev_data_result::copied);
	CHECK(problem.empty());
	CHECK(read(dev_root / "Author-Mod" / "data.sjson") == "{}");
	CHECK(read(dev_root / "Author-Mod" / "sub" / "extra.txt") == "x"); // nested folders copy too
	CHECK(!std::filesystem::exists(dev_root / ".copying-Author-Mod")); // the copy moved into place
	CHECK(read(plugins / "Author-Mod" / "data.sjson") == "{}"); // the installed folder stays untouched
}

TEST("an existing dev data folder is never overwritten (#109)")
{
	const auto root     = new_folder("dev-data-keep");
	const auto plugins  = root / "plugins_data";
	const auto dev_root = root / "dev_data";
	write(plugins / "Author-Mod" / "new.sjson", "{}");
	write(dev_root / "Author-Mod" / "save.json", "mine");
	std::string problem;

	const auto result = ensure_dev_data_folder(plugins / "Author-Mod", dev_root, "Author-Mod", problem);

	CHECK(result == dev_data_result::already_exists);
	CHECK(problem.empty());
	CHECK(read(dev_root / "Author-Mod" / "save.json") == "mine"); // the mod's persistent state stays
	CHECK(!std::filesystem::exists(dev_root / "Author-Mod" / "new.sjson")); // the installed data is not merged in
}

TEST("a missing installed data folder gives an empty dev data folder (#109)")
{
	const auto root     = new_folder("dev-data-missing");
	const auto dev_root = root / "dev_data";
	std::string problem;

	const auto result = ensure_dev_data_folder(root / "gone", dev_root, "Author-Mod", problem);

	CHECK(result == dev_data_result::no_installed_data);
	CHECK(problem.empty()); // nothing went wrong; the mod had no installed data
	// The empty folder keeps the mod data paths the same on each start (review fix).
	CHECK(std::filesystem::is_directory(dev_root / "Author-Mod"));
	CHECK(std::filesystem::is_empty(dev_root / "Author-Mod"));
}

TEST("an empty installed data folder still gives a dev data folder (#109)")
{
	const auto root     = new_folder("dev-data-empty");
	const auto plugins  = root / "plugins_data";
	std::filesystem::create_directories(plugins / "Author-Mod");
	const auto dev_root = root / "dev_data";
	std::string problem;

	const auto result = ensure_dev_data_folder(plugins / "Author-Mod", dev_root, "Author-Mod", problem);

	CHECK(result == dev_data_result::copied);
	CHECK(std::filesystem::is_directory(dev_root / "Author-Mod"));
}

TEST("a linked installed data folder gives an empty dev data folder (#109)")
{
	const auto root     = new_folder("dev-data-link-source");
	const auto real     = root / "real-data";
	const auto plugins  = root / "plugins_data";
	write(real / "data.sjson", "{}");
	std::filesystem::create_directories(plugins);
	std::filesystem::create_directory_symlink(real, plugins / "Author-Mod");
	const auto dev_root = root / "dev_data";
	std::string problem;

	// The copy never follows links: a linked source is no_installed_data and gets an empty dev data folder,
	// so the mod data paths stay the same on each start (review fix).
	const auto result = ensure_dev_data_folder(plugins / "Author-Mod", dev_root, "Author-Mod", problem);
	CHECK(result == dev_data_result::no_installed_data);
	CHECK(std::filesystem::is_directory(dev_root / "Author-Mod"));
	CHECK(std::filesystem::is_empty(dev_root / "Author-Mod"));
	CHECK(std::filesystem::is_regular_file(real / "data.sjson")); // the link target stays untouched
}

TEST("a link inside the source is skipped (#109)")
{
	const auto root     = new_folder("dev-data-link-file");
	const auto plugins  = root / "plugins_data";
	const auto outside  = root / "outside";
	write(outside / "secret.sjson", "{}");
	write(plugins / "Author-Mod" / "data.sjson", "{}");
	std::filesystem::create_symlink(outside / "secret.sjson", plugins / "Author-Mod" / "link.sjson");
	const auto dev_root = root / "dev_data";
	std::string problem;

	const auto result = ensure_dev_data_folder(plugins / "Author-Mod", dev_root, "Author-Mod", problem);
	CHECK(result == dev_data_result::copied);
	CHECK(std::filesystem::is_regular_file(dev_root / "Author-Mod" / "data.sjson"));
	CHECK(!std::filesystem::exists(dev_root / "Author-Mod" / "link.sjson")); // the link is skipped, not followed
}

TEST("a file or a link in the way of the destination is a failed copy (#109)")
{
	const auto root     = new_folder("dev-data-file-dest");
	const auto plugins  = root / "plugins_data";
	const auto outside  = root / "outside";
	const auto dev_root = root / "dev_data";
	write(plugins / "Author-Mod" / "data.sjson", "{}");
	write(dev_root / "Author-Mod", "in the way");
	write(outside / "data.sjson", "{}");
	std::string problem;

	const auto result = ensure_dev_data_folder(plugins / "Author-Mod", dev_root, "Author-Mod", problem);
	CHECK(result == dev_data_result::failed);
	CHECK(!problem.empty());
	CHECK(read(dev_root / "Author-Mod") == "in the way"); // the loader deletes nothing
	CHECK(!std::filesystem::exists(dev_root / ".copying-Author-Mod")); // the staging rule comes after this check

	// A link in the way is failed too, and the link stays.
	std::error_code ec;
	std::filesystem::remove(dev_root / "Author-Mod");
	std::filesystem::create_symlink(outside, dev_root / "Author-Mod", ec);
	CHECK(!ec);
	const auto second = ensure_dev_data_folder(plugins / "Author-Mod", dev_root, "Author-Mod", problem);
	CHECK(second == dev_data_result::failed);
	CHECK(std::filesystem::is_symlink(dev_root / "Author-Mod"));
}

TEST("a leftover staging folder stops the copy and stays (#109)")
{
	const auto root     = new_folder("dev-data-staging");
	const auto plugins  = root / "plugins_data";
	const auto dev_root = root / "dev_data";
	write(plugins / "Author-Mod" / "data.sjson", "{}");
	std::filesystem::create_directories(dev_root / ".copying-Author-Mod");
	std::string problem;

	const auto result = ensure_dev_data_folder(plugins / "Author-Mod", dev_root, "Author-Mod", problem);
	CHECK(result == dev_data_result::failed);
	CHECK(!problem.empty());
	CHECK(std::filesystem::is_directory(dev_root / ".copying-Author-Mod")); // the staging folder stays for the dev
	CHECK(!std::filesystem::exists(dev_root / "Author-Mod"));
}

TEST("the stale list warns about dev data folders the scan does not know (#109)")
{
	const auto root     = new_folder("dev-data-stale");
	const auto dev_root = root / "dev_data";
	std::filesystem::create_directories(dev_root / "Known-Mod");
	std::filesystem::create_directories(dev_root / "Gone-Mod");
	std::filesystem::create_directories(dev_root / "Other-Zed");
	write(dev_root / "notes.txt", "");
	std::filesystem::create_directories(dev_root / ".copying-Known-Mod");
	std::error_code ec;
	std::filesystem::create_directory_symlink(root / "outside", dev_root / "Linked-Mod", ec);

	local_mod known;
	known.guid = "Known-Mod";

	// Only real folders directly under the root count. Files, links, and the loader's staging names are
	// skipped. The result is sorted.
	const std::vector<std::string> expected{ "Gone-Mod", "Other-Zed" };
	CHECK(stale_dev_data_ids(dev_root, { known }) == expected);

	// A missing root has nothing to warn about, and the call never throws.
	CHECK(stale_dev_data_ids(root / "gone", { known }).empty());
}

// ---- The data folders of the session (#117) ----

TEST("a data folder path is clean (#117)")
{
	CHECK(clean_data_folder("/p/Mod/./data") == std::filesystem::path("/p/Mod/data"));
	CHECK(clean_data_folder("/p/Mod/data/") == std::filesystem::path("/p/Mod/data"));
	CHECK(clean_data_folder("/p/Mod/x/../data") == std::filesystem::path("/p/Mod/data"));
	CHECK(clean_data_folder("/") == std::filesystem::path("/"));
	CHECK(clean_data_folder("").empty());
}

TEST("the installed mod folder names (#117)")
{
	const auto root    = new_folder("installed-names");
	const auto plugins = root / "plugins";
	std::filesystem::create_directories(plugins / "Author-ModA");
	std::filesystem::create_directories(root / "elsewhere" / "Author-Linked");
	write(plugins / "notes.txt", "");
	std::error_code ec;
	std::filesystem::create_directory_symlink(root / "elsewhere" / "Author-Linked", plugins / "Author-Linked", ec);

	// A linked installed mod counts, like the installed-mod scan of the loader. A file does not count.
	const std::set<std::string> expected{"Author-Linked", "Author-ModA"};
	CHECK(installed_mod_folder_names(plugins) == expected);
	CHECK(installed_mod_folder_names(root / "gone").empty()); // a missing folder gives an empty list, no throw
}

TEST("the data folder of each local mod (#117)")
{
	const auto root         = new_folder("choose-data");
	const auto plugins_data = root / "plugins_data";
	const auto dev_root     = root / "dev_data";
	write(plugins_data / "Author-Copied" / "data.sjson", "{}");

	local_mod with_entry; // replaces an installed mod and has a ./plugins_data entry
	with_entry.guid     = "Author-Entry";
	with_entry.data_dir = root / "project" / "." / "data";
	local_mod new_mod; // a new mod with no data entry
	new_mod.guid = "Author-New";
	local_mod copied; // replaces an installed mod with data, no entry
	copied.guid = "Author-Copied";
	local_mod new_with_entry; // a new mod with a data entry
	new_with_entry.guid     = "Author-NewEntry";
	new_with_entry.data_dir = root / "other" / "data";

	const std::set<std::string> installed{"Author-Entry", "Author-Copied"};
	const auto choices = choose_data_folders({with_entry, new_mod, copied, new_with_entry}, installed, plugins_data, dev_root);

	CHECK(choices.size() == 4);
	CHECK(choices[0].guid == "Author-Entry" && choices[0].folder == root / "project" / "data"); // the entry, clean
	CHECK(choices[1].guid == "Author-New" && choices[1].folder.empty()); // the default path
	CHECK(choices[2].guid == "Author-Copied" && choices[2].folder == dev_root / "Author-Copied");
	CHECK(read(dev_root / "Author-Copied" / "data.sjson") == "{}"); // the copy was made
	CHECK(choices[3].guid == "Author-NewEntry" && choices[3].folder == root / "other" / "data");
	CHECK(!std::filesystem::exists(dev_root / "Author-Entry")); // the project entry wins, so no dev data folder

	// With no dev data root, a replaced mod with no entry keeps the default path, and nothing is made.
	const auto no_root = choose_data_folders({copied}, installed, plugins_data, {});
	CHECK(no_root.size() == 1 && no_root[0].folder.empty());
}

TEST("the scan plan skips the installed data of a replaced mod (#117)")
{
	const std::vector<data_folder_choice> choices{
	    {.guid = "Author-Entry", .folder = "/p/Entry/data"},
	    {.guid = "Author-New", .folder = {}},
	    {.guid = "Author-Copied", .folder = "/dev_data/Author-Copied"},
	    {.guid = "Author-Same", .folder = "/p/Entry/data"}, // the same folder two times is scanned one time
	};
	const auto plan = make_data_scan_plan(choices);

	const std::set<std::string> skip{"Author-Copied", "Author-Entry", "Author-Same"};
	CHECK(plan.skip_names == skip); // a mod with the default path is not skipped: the usual scan reads it
	CHECK(plan.local_roots.size() == 2);
	CHECK(plan.local_roots[0] == std::filesystem::path("/p/Entry/data"));
	CHECK(plan.local_roots[1] == std::filesystem::path("/dev_data/Author-Copied"));
	CHECK(make_data_scan_plan({}).local_roots.empty());
}

TEST("a path in a mod data folder, for the absolute path rule (#117)")
{
	CHECK(path_in_folder("/p/Mod/data/a.pkg", "/p/Mod/data"));
	CHECK(path_in_folder("/p/Mod/data", "/p/Mod/data"));
	CHECK(path_in_folder("/p/Mod/data/a.pkg", "/p/Mod/data/")); // a trailing separator on the folder
	CHECK(!path_in_folder("/p/Mod/data2/a.pkg", "/p/Mod/data")); // a longer name is a different folder
	CHECK(!path_in_folder("/p/Mod", "/p/Mod/data"));
	CHECK(!path_in_folder("/p/Mod/data/a.pkg", ""));
	CHECK(!path_in_folder("GR2/_Optimized/a.gpk", "/p/Mod/data"));
}

// ---- The data path redirect (#117), from mod_path.hpp ----

TEST("a plugins_data path of a local mod goes to its data folder (#117)")
{
	const std::vector<h2_data_redirect> redirects{
	    {.from = "/root/plugins_data/Author-Mod", .to = "/p/Mod/data"},
	    {.from = "/root/plugins_data/Author-Dev", .to = "/root/dev_data/Author-Dev"},
	};

	CHECK(h2_apply_data_redirects("/root/plugins_data/Author-Mod/Content/a.map_text", redirects) == "/p/Mod/data/Content/a.map_text");
	CHECK(h2_apply_data_redirects("/root/plugins_data/Author-Mod", redirects) == "/p/Mod/data");
	CHECK(h2_apply_data_redirects("/root/plugins_data/Author-Dev/cache/x.sjson", redirects) == "/root/dev_data/Author-Dev/cache/x.sjson");

	// No change: another mod, a longer name, the root itself, a relative path, and an empty path.
	CHECK(h2_apply_data_redirects("/root/plugins_data/Author-Other/a.txt", redirects) == "/root/plugins_data/Author-Other/a.txt");
	CHECK(h2_apply_data_redirects("/root/plugins_data/Author-Mod2/a.txt", redirects) == "/root/plugins_data/Author-Mod2/a.txt");
	CHECK(h2_apply_data_redirects("/root/plugins_data", redirects) == "/root/plugins_data");
	CHECK(h2_apply_data_redirects("plugins_data/Author-Mod/a.txt", redirects) == "plugins_data/Author-Mod/a.txt");
	CHECK(h2_apply_data_redirects("", redirects).empty());

	// "." and ".." parts are removed first: "./" stays in the folder, "../" can leave it.
	CHECK(h2_apply_data_redirects("/root/plugins_data/./Author-Mod/a.txt", redirects) == "/p/Mod/data/a.txt");
	CHECK(h2_apply_data_redirects("/root/plugins_data/Author-Mod/../Author-Other/a.txt", redirects)
	      == "/root/plugins_data/Author-Mod/../Author-Other/a.txt");

	// With no redirects (dev mode off), nothing changes.
	CHECK(h2_apply_data_redirects("/root/plugins_data/Author-Mod/a.txt", {}) == "/root/plugins_data/Author-Mod/a.txt");
}

TEST("the mod path changes separators, then applies the redirect (#117)")
{
	auto& redirects = h2_data_redirects();
	const auto saved = redirects;
	redirects        = {{.from = "/root/plugins_data/Author-Mod", .to = "/p/Mod/data"}};

	// A Windows path from a mod: the separators change first, so the redirect matches.
	CHECK(h2_mod_path("/root/plugins_data/Author-Mod\\cache\\a.txt") == "/p/Mod/data/cache/a.txt");
	CHECK(h2_mod_path("C:\\x") == "C:/x");

	redirects = saved; // the other tests use the empty list
}

// Every real file under a folder, with its text and its permission bits, keyed by the path under the folder.
static std::map<std::string, std::pair<std::string, std::filesystem::perms>> tree_listing(const std::filesystem::path& folder)
{
	std::map<std::string, std::pair<std::string, std::filesystem::perms>> listing;
	for (const auto& entry : std::filesystem::recursive_directory_iterator(folder))
	{
		const auto path = entry.path();
		const auto key  = std::filesystem::relative(path, folder).string();
		if (entry.is_symlink())
		{
			listing[key] = {"<link>", std::filesystem::perms::none};
		}
		else if (entry.is_regular_file())
		{
			listing[key] = {read(path), entry.status().permissions()};
		}
		else
		{
			listing[key] = {"<folder>", std::filesystem::perms::none};
		}
	}
	return listing;
}

TEST("the clone copy and the normal copy give the same dev data folder (#122)")
{
	const auto root    = new_folder("dev-data-clone");
	const auto plugins = root / "plugins_data";
	const auto outside = root / "outside";
	write(outside / "secret.sjson", "secret");
	write(plugins / "Author-Mod" / "data.sjson", "{}");
	write(plugins / "Author-Mod" / "sub" / "deep" / "extra.txt", "x");
	write(plugins / "Author-Mod" / "empty.txt", "");
	std::filesystem::create_directories(plugins / "Author-Mod" / "empty-folder");
	std::filesystem::permissions(plugins / "Author-Mod" / "data.sjson", std::filesystem::perms::owner_read | std::filesystem::perms::owner_write
	                                                                       | std::filesystem::perms::owner_exec);
	std::filesystem::create_symlink(outside / "secret.sjson", plugins / "Author-Mod" / "link.sjson");
	std::filesystem::create_directory_symlink(outside, plugins / "Author-Mod" / "link-folder");
	for (const auto& name : special_names())
	{
		write(plugins / "Author-Mod" / name / "file.txt", name);
	}

	std::string problem;
	CHECK(ensure_dev_data_folder(plugins / "Author-Mod", root / "with_clone", "Author-Mod", problem, true) == dev_data_result::copied);
	CHECK(problem.empty());
	CHECK(ensure_dev_data_folder(plugins / "Author-Mod", root / "without_clone", "Author-Mod", problem, false)
	      == dev_data_result::copied);
	CHECK(problem.empty());

	const auto cloned = tree_listing(root / "with_clone" / "Author-Mod");
	const auto copied = tree_listing(root / "without_clone" / "Author-Mod");
	CHECK(cloned == copied);
	CHECK(cloned.contains("sub/deep/extra.txt"));
	CHECK(cloned.contains("empty-folder"));
	CHECK(!cloned.contains("link.sjson"));  // links are skipped, never followed, in both ways
	CHECK(!cloned.contains("link-folder"));
	CHECK(!copied.contains("link-folder"));

	// A change to the clone does not change the installed file.
	write(root / "with_clone" / "Author-Mod" / "sub" / "deep" / "extra.txt", "changed");
	CHECK(read(plugins / "Author-Mod" / "sub" / "deep" / "extra.txt") == "x");
	CHECK(read(outside / "secret.sjson") == "secret");
}

TEST("the data tree size counts real files only (#122)")
{
	const auto root = new_folder("dev-data-size");
	write(root / "data" / "a.txt", "12345");
	write(root / "data" / "sub" / "b.txt", "123");
	write(root / "outside" / "big.txt", std::string(1000, 'x'));
	std::filesystem::create_symlink(root / "outside" / "big.txt", root / "data" / "link.txt");
	std::filesystem::create_directory_symlink(root / "outside", root / "data" / "link-folder");

	const auto size = measure_data_tree(root / "data");
	CHECK(size.files == 2);
	CHECK(size.bytes == 8);

	const auto missing = measure_data_tree(root / "gone");
	CHECK(missing.files == 0);
	CHECK(missing.bytes == 0);
}

TEST("the data size text for the log (#122)")
{
	CHECK(format_data_size(0) == "0 bytes");
	CHECK(format_data_size(1023) == "1023 bytes");
	CHECK(format_data_size(1024) == "1.0 KB");
	CHECK(format_data_size(1536) == "1.5 KB");
	CHECK(format_data_size(5ull * 1024 * 1024 * 1024 + 100ull * 1024 * 1024) == "5.1 GB");
}
