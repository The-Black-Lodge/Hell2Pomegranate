#include "test.hpp"

#include "game_build.h"

#include <string>

using namespace h2test;
namespace fs = std::filesystem;

TEST("only a listed game build is tested")
{
	CHECK(h2_game_build_is_tested("1.143476"));
	CHECK(!h2_game_build_is_tested("1.999999"));
	CHECK(!h2_game_build_is_tested("143476"));
	CHECK(!h2_game_build_is_tested(""));
	CHECK(!h2_game_build_is_tested(nullptr));
}

TEST("the untested build setting is off unless the player allows it")
{
	CHECK(!h2_config_text_allows_untested_build(nullptr));
	CHECK(!h2_config_text_allows_untested_build(""));
	CHECK(!h2_config_text_allows_untested_build("[Logging]\nAllow Untested Build = true\n"));
	CHECK(h2_config_text_allows_untested_build("[Game]\nAllow Untested Build = true\n"));
	CHECK(h2_config_text_allows_untested_build("[Game]\nAllow Untested Build = TRUE\n"));
	CHECK(!h2_config_text_allows_untested_build("[Game]\nAllow Untested Build = false\n"));
}

TEST("an untested build blocks mods unless the settings file allows it")
{
	const auto folder = new_folder("game-build");
	const auto cfg = folder / "Hell2Pomegranate-General.cfg";
	const auto link = folder / "link.cfg";
	write(cfg, "[Game]\nAllow Untested Build = true\n");
	CHECK(!h2_untested_build_blocks_mods("1.143476", cfg.c_str()));
	CHECK(!h2_untested_build_blocks_mods("9.9.9", cfg.c_str()));
	write(cfg, "[Game]\nAllow Untested Build = false\n");
	CHECK(h2_untested_build_blocks_mods("9.9.9", cfg.c_str()));
	CHECK(!h2_untested_build_blocks_mods("1.143476", cfg.c_str()));
	fs::create_symlink(cfg.filename(), link);
	CHECK(!h2_config_file_allows_untested_build(link.c_str()));
	CHECK(h2_untested_build_blocks_mods("9.9.9", link.c_str()));
	CHECK(read(cfg).find("Allow Untested Build = false") != std::string::npos);
}
