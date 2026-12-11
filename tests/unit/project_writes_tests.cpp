// The project folder write warning rules (#116), from project_writes.cpp.
#include "test.hpp"

#include "hell2pomegranate/project_writes.hpp"

#include <filesystem>
#include <string>

using namespace h2test;
using namespace h2_project_writes;

TEST("a path in the project folder is inside (#116)")
{
	CHECK(is_inside("/dev/Mod", "/dev/Mod"));
	CHECK(is_inside("/dev/Mod", "/dev/Mod/data/a.sjson"));
	CHECK(is_inside("/dev/Mod/", "/dev/Mod/a.txt")); // a trailing separator on the root
	CHECK(!is_inside("/dev/Mod", "/dev/Other/a.txt"));
	CHECK(!is_inside("/dev/Mod", "/dev")); // the parent folder is not inside
	CHECK(!is_inside("/dev/Mod", "/dev/Mod2/a.txt")); // a name that starts with the root name is not inside
}

TEST("the inside check is lexical and normalizes the paths (#116)")
{
	// "." and "x/.." parts do not change the result. The paths do not exist: the check does not read the disk.
	CHECK(is_inside("/dev/Mod/./data", "/dev/Mod/data/a.sjson"));
	CHECK(is_inside("/dev/Mod", "/dev/Mod/x/../a.txt"));
	CHECK(!is_inside("/dev/Mod", "/dev/Mod/../Other/a.txt")); // ".." can leave the project folder
	CHECK(is_inside("/dev/Mod", "/dev/Other/../Mod/a.txt"));
}

TEST("the inside check ignores ASCII case (#116)")
{
	// The default macOS disk format ignores case, so "/Dev/mod" is the same folder as "/dev/Mod".
	CHECK(is_inside("/dev/Mod", "/DEV/mod/a.txt"));
	CHECK(!is_inside("/dev/Mod", "/dev/Mód/a.txt")); // only ASCII letters ignore case
}

TEST("empty and relative paths in the inside check (#116)")
{
	CHECK(!is_inside("", "/dev/Mod/a.txt"));
	CHECK(!is_inside("/dev/Mod", ""));

	// A relative path is relative to the current folder, as for the Lua io functions.
	const auto here = std::filesystem::current_path();
	CHECK(is_inside(here, "a.txt"));
	CHECK(is_inside(here / "Mod", "Mod/./a.txt"));
	CHECK(!is_inside(here / "Mod", "Other/a.txt"));
}

TEST("the inside check does not follow links (#116)")
{
	const auto root    = new_folder("project-writes-links");
	const auto project = root / "Mod";
	const auto outside = root / "outside";
	std::filesystem::create_directories(project);
	std::filesystem::create_directories(outside);

	// A link outside the project that points into it: the path is not inside the project folder (a known limit).
	std::error_code ec;
	std::filesystem::create_directory_symlink(project, outside / "to-project", ec);
	CHECK(!ec);
	CHECK(!is_inside(project, outside / "to-project" / "a.txt"));

	// A link inside the project that points out of it: the path is inside, by its name.
	std::filesystem::create_directory_symlink(outside, project / "to-outside", ec);
	CHECK(!ec);
	CHECK(is_inside(project, project / "to-outside" / "a.txt"));
}

TEST("io.open write modes (#116)")
{
	CHECK(!is_write_mode(""));
	CHECK(!is_write_mode("r"));
	CHECK(!is_write_mode("rb"));
	CHECK(is_write_mode("w"));
	CHECK(is_write_mode("wb"));
	CHECK(is_write_mode("a"));
	CHECK(is_write_mode("a+"));
	CHECK(is_write_mode("r+"));
	CHECK(is_write_mode("r+b"));
}

TEST("the tracker reports the first write into each project folder (#116)")
{
	tracker t;
	CHECK(!t.note("/dev/ModA/a.txt")); // no project folders: nothing to report

	t.set_projects({{.guid = "Author-ModA", .root = "/dev/ModA"}, {.guid = "Author-ModB", .root = "/dev/ModB"}});

	const auto first = t.note("/dev/ModA/data/a.sjson");
	CHECK(first.has_value());
	CHECK(first && first->guid == "Author-ModA");
	CHECK(first && first->root == std::filesystem::path("/dev/ModA"));
	CHECK(first && first->first);

	const auto second = t.note("/dev/ModA/data/b.sjson");
	CHECK(second && !second->first); // a later write into the same folder is not the first

	const auto other = t.note("/dev/ModB/c.txt");
	CHECK(other && other->guid == "Author-ModB" && other->first); // each project folder has its own first write

	CHECK(!t.note("/elsewhere/a.txt")); // a write out of all project folders is not reported

	// A Lua state reload sets the project folders again. The record of earlier writes stays, so the warning
	// comes one time in each game session. A removed project folder is not reported.
	t.set_projects({{.guid = "Author-ModA", .root = "/dev/ModA"}, {.guid = "Author-ModC", .root = "/dev/ModC"}});
	const auto again = t.note("/dev/ModA/a.txt");
	CHECK(again && !again->first);
	const auto added = t.note("/dev/ModC/d.txt");
	CHECK(added && added->first);
	CHECK(!t.note("/dev/ModB/c.txt"));
}
