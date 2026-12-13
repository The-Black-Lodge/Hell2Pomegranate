// The dev mode config settings (#107, #139), from dev_mode.cpp. The comments in the config file tell a mod author how to
// use the settings (#136), so these checks read the file that the bind calls write.
#include "test.hpp"

#include "config/config.hpp"
#include "hell2pomegranate/dev_mode.hpp"

using namespace h2test;

namespace
{
	// Opens the config file at path, as the loader does at start, and binds the dev mode settings. Returns the file
	// text after the bind calls. The earlier general config comes back when the test ends.
	struct general_config
	{
		std::unique_ptr<toml_v2::config_file> earlier;

		explicit general_config(const std::filesystem::path& path)
		{
			earlier = std::move(big::config::general);
			big::config::general = std::make_unique<toml_v2::config_file>(path.string(), true, "Hell2Modding-Hell2Modding");
			h2_dev_mode::init();
		}

		~general_config()
		{
			big::config::general = std::move(earlier);
		}
	};

	std::filesystem::path config_path(const std::string& name)
	{
		const auto folder = new_folder(name) / "config";
		std::filesystem::create_directories(folder);
		return folder / "Hell2Pomegranate-General.cfg";
	}
} // namespace

TEST("the dev mode settings are written with comments that explain them")
{
	const auto path = config_path("dev mode config");
	general_config config(path);
	const auto text = read(path);

	CHECK(!h2_dev_mode::enabled());
	CHECK(h2_dev_mode::include_paths().empty());
	CHECK(h2_dev_mode::exclude_paths().empty());

	CHECK(text.find("[Developer]\n") != std::string::npos);
	CHECK(text.find("Enabled = false\n") != std::string::npos);
	CHECK(text.find("IncludePaths = \n") != std::string::npos);
	CHECK(text.find("ExcludePaths = \n") != std::string::npos);
	CHECK(text.find("[General]") == std::string::npos);

	// Each line of a description is a "## " comment line, and each path setting has an example.
	CHECK(text.find("## Set to true to load mods in development from your own folders.\n"
	                "## The loader searches the folders in IncludePaths for mod projects.\n")
	      != std::string::npos);
	CHECK(text.find("## A change to this setting starts when the game starts again.\n") != std::string::npos);
	CHECK(text.find("## The folders to search for mod projects. A mod project is a folder with a thunderstore.toml file.\n")
	      != std::string::npos);
	CHECK(text.find("## Use the same format as IncludePaths.\n") != std::string::npos);
	CHECK(text.find("## Example: ~/repos;~/mods\n") != std::string::npos);
	CHECK(text.find("## Example: ~/repos/old-mods\n") != std::string::npos);
	CHECK(text.find("\n## \n") == std::string::npos); // no empty comment lines
}

TEST("the 0.2.0 dev mode settings move to the [Developer] section")
{
	const auto path = config_path("dev mode old settings");
	write(path,
	      "[General]\n"
	      "OtherSetting = kept\n"
	      "DevMode = true\n"
	      "AutoImportLocalModsFromPaths = /mods/a;/mods/b\n"
	      "AutoImportLocalModsExcludePaths = /mods/a/old\n");
	general_config config(path);
	const auto text = read(path);

	CHECK(h2_dev_mode::enabled());
	CHECK(h2_dev_mode::include_paths() == (std::vector<std::filesystem::path>{ "/mods/a", "/mods/b" }));
	CHECK(h2_dev_mode::exclude_paths() == (std::vector<std::filesystem::path>{ "/mods/a/old" }));

	CHECK(text.find("Enabled = true\n") != std::string::npos);
	CHECK(text.find("IncludePaths = /mods/a;/mods/b\n") != std::string::npos);
	CHECK(text.find("ExcludePaths = /mods/a/old\n") != std::string::npos);
	CHECK(text.find("DevMode") == std::string::npos);
	CHECK(text.find("AutoImportLocalMods") == std::string::npos);
	CHECK(text.find("[General]\n") != std::string::npos); // other settings in [General] stay
	CHECK(text.find("OtherSetting = kept\n") != std::string::npos);
}

TEST("a [Developer] setting that is set wins over the old setting")
{
	const auto path = config_path("dev mode both settings");
	write(path,
	      "[Developer]\n"
	      "Enabled = false\n"
	      "IncludePaths = /new\n"
	      "\n"
	      "[General]\n"
	      "DevMode = true\n"
	      "AutoImportLocalModsFromPaths = /old\n"
	      "AutoImportLocalModsExcludePaths = /old/skip\n");
	general_config config(path);
	const auto text = read(path);

	CHECK(!h2_dev_mode::enabled());
	CHECK(h2_dev_mode::include_paths() == (std::vector<std::filesystem::path>{ "/new" }));
	// ExcludePaths was not in the file, so it takes the old value.
	CHECK(h2_dev_mode::exclude_paths() == (std::vector<std::filesystem::path>{ "/old/skip" }));

	CHECK(text.find("DevMode") == std::string::npos);
	CHECK(text.find("AutoImportLocalMods") == std::string::npos);
	CHECK(text.find("[General]") == std::string::npos); // the section had only old settings
}
