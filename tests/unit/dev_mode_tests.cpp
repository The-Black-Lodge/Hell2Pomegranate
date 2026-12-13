// The dev mode config settings (#107), from dev_mode.cpp. The comments in the config file tell a mod author how to
// use the settings (#136), so these checks read the file that the bind calls write.
#include "test.hpp"

#include "config/config.hpp"
#include "hell2pomegranate/dev_mode.hpp"

using namespace h2test;

TEST("the dev mode settings are written with comments that explain them")
{
	const auto path = new_folder("dev mode config") / "config" / "Hell2Pomegranate-General.cfg";
	auto earlier    = std::move(big::config::general);
	big::config::general = std::make_unique<toml_v2::config_file>(path.string(), true, "Hell2Modding-Hell2Modding");
	h2_dev_mode::init();
	const auto text = read(path);

	CHECK(!h2_dev_mode::enabled());
	CHECK(h2_dev_mode::from_paths().empty());
	CHECK(h2_dev_mode::exclude_paths().empty());

	CHECK(text.find("DevMode = false\n") != std::string::npos);
	CHECK(text.find("AutoImportLocalModsFromPaths = \n") != std::string::npos);
	CHECK(text.find("AutoImportLocalModsExcludePaths = \n") != std::string::npos);

	// Each line of a description is a "## " comment line, and each path setting has an example.
	CHECK(text.find("## Set to true to load mods in development from your own folders.\n"
	                "## The loader searches the folders in AutoImportLocalModsFromPaths for mod projects.\n")
	      != std::string::npos);
	CHECK(text.find("## A change to this setting starts when the game starts again.\n") != std::string::npos);
	CHECK(text.find("## The folders to search for mod projects. A mod project is a folder with a thunderstore.toml file.\n")
	      != std::string::npos);
	CHECK(text.find("## Example: ~/repos;~/mods\n") != std::string::npos);
	CHECK(text.find("## Example: ~/repos/old-mods\n") != std::string::npos);
	CHECK(text.find("\n## \n") == std::string::npos); // no empty comment lines

	big::config::general = std::move(earlier);
}
