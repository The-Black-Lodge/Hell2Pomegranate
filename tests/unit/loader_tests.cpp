// Tests for loader code that doesn't need the game: start options, paths, settings, known patterns and mod patches.
#include "test.hpp"

#include "config/config.hpp"
#include "file_manager/file_manager.hpp"
#include "h2macos/mod_patches.hpp"
#include "h2macos/mod_path.hpp"
#include "hades2/pdb_symbol_map.hpp"
#include "lua/bindings/memory_known_patterns.hpp"
#include "paths/paths.hpp"
#include "rom/rom.hpp"

#include <array>
#include <cstdlib>
#include <crt_externs.h>

using namespace h2test;

// ---- Turning mods off ----

static bool enabled_with(std::vector<std::string> args, const char* env = nullptr)
{
	std::vector<char*> argv{const_cast<char*>("game")};
	for (auto& arg : args)
	{
		argv.push_back(arg.data());
	}
	const int count = (int)argv.size();
	argv.push_back(nullptr);

	const int old_count = *_NSGetArgc();
	char** old_args     = *_NSGetArgv();
	*_NSGetArgc()       = count;
	*_NSGetArgv()       = argv.data();
	env ? setenv("rom_enabled", env, 1) : unsetenv("rom_enabled");
	rom::g_enabled_reason = rom::enabled_reason::NOT_INIT;
	const bool enabled    = rom::is_rom_enabled();
	unsetenv("rom_enabled");
	*_NSGetArgc() = old_count;
	*_NSGetArgv() = old_args;
	return enabled;
}

TEST("mods are on unless an option turns them off")
{
	CHECK(enabled_with({}));
	CHECK(!enabled_with({"--rom_enabled", "false"})); // what h2macmods sends through Steam
	CHECK(!enabled_with({"--rom_enabled=false"}));
	CHECK(!enabled_with({"-rom_enabled", "0"}));
	CHECK(!enabled_with({"--other", "--rom_enabled", "FALSE"}));
	CHECK(enabled_with({"--rom_enabled", "true"}));
	CHECK(enabled_with({"--rom_enabled"}));
	CHECK(!enabled_with({}, "false"));
	CHECK(enabled_with({"--rom_enabled", "true"}, "false")); // the argument wins
}

// ---- Paths and files ----

TEST("mod paths use / on a Mac")
{
	CHECK(h2_mod_path("Scripts\\Meta\\File.lua") == "Scripts/Meta/File.lua");
	CHECK(h2_mod_path("already/fine") == "already/fine");
	CHECK(h2_mod_path("").empty());
}

TEST("the mod folder is in Application Support, unless it is set")
{
	unsetenv("rom_modding_root_folder");
	const auto home = std::filesystem::path(std::getenv("HOME"));
	CHECK(big::paths::get_project_root_folder() == home / "Library" / "Application Support" / "h2macos");
	CHECK(std::filesystem::is_directory(home / "Library" / "Application Support" / "h2macos"));

	for (const auto& name : special_names())
	{
		const auto folder = new_folder(name);
		setenv("rom_modding_root_folder", folder.c_str(), 1);
		CHECK_FOR(big::paths::get_project_root_folder() == folder, name);
		unsetenv("rom_modding_root_folder");

		setenv("HOME", folder.c_str(), 1);
		const auto root = big::paths::get_project_root_folder();
		CHECK_FOR(root == folder / "Library" / "Application Support" / "h2macos" && std::filesystem::is_directory(root), name);
		setenv("HOME", home.c_str(), 1);
	}
}

TEST("files and settings work in folders with special names")
{
	rom::init("Hell2Modding", "Hades II", "rom");
	for (const auto& name : special_names())
	{
		const auto root = new_folder(name);
		big::g_file_manager.init(root);
		const auto data = big::g_file_manager.get_project_folder("plugins_data").get_path();
		CHECK_FOR(data == root / "plugins_data" && std::filesystem::is_directory(data), name);
		const auto file = big::g_file_manager.get_project_file("./LogOutput.log").get_path();
		CHECK_FOR(file.lexically_normal() == root / "LogOutput.log", name);

		// A setting saved in one session is read in the next.
		const auto path = root / "config" / "Test.cfg";
		{
			toml_v2::config_file settings(path.string(), true, "Test-Mod");
			auto* number = settings.bind("Section", "Number", 5, "A number");
			CHECK_FOR(number->get_value() == 5, name);
			number->set_value(7);
		}
		CHECK_FOR(read(path).find("Number = 7") != std::string::npos, name);
		toml_v2::config_file settings(path.string(), true, "Test-Mod");
		CHECK_FOR(settings.bind("Section", "Number", 5, "A number")->get_value() == 7, name);
	}
}

// ---- Known patterns ----

static const char* k_impact = "48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B0";

TEST("only exact known patterns match")
{
	namespace patterns = lua::memory::known_patterns;
	big::hades2_symbol_to_address.m_map["sgg::Projectile::CheckProjectileImpact"] = 0x1234;
	big::hades2_symbol_to_address.m_map["sgg::ProjectileManager::Get"]            = 0x5678;

	CHECK(patterns::find(k_impact) == 0x1234);
	std::string messy = k_impact;
	messy.replace(messy.find(' '), 1, "   ");
	std::transform(messy.begin(), messy.end(), messy.begin(), ::tolower);
	CHECK(patterns::find(" " + messy + " ") == 0x1234); // spaces and capitals don't matter
	CHECK(patterns::find("48 83 EC 48 48 8B 05 ? ? ? ? 48 33 C4 48 89 44 24 38 89 4C 24 20 83 F9 FF 74 64 0F 57 C0 4C") == 0x5678);

	CHECK(patterns::find("") == 0);
	CHECK(patterns::find("48 8B C4") == 0); // only the start of a known pattern
	CHECK(patterns::find(std::string(k_impact) + " 00") == 0);
	std::string changed = k_impact;
	changed.back()      = '1';
	CHECK(patterns::find(changed) == 0);
}

TEST("a patch isn't used on game code that doesn't match")
{
	namespace patterns = lua::memory::known_patterns;
	std::array<uint32_t, 128> code{};
	const auto before   = code;
	const auto function = (uintptr_t)code.data();
	big::hades2_symbol_to_address.m_map["sgg::Projectile::CheckProjectileImpact"] = function;

	CHECK(!patterns::apply_mid_hook("test", function + 0x82));
	CHECK(!patterns::apply_mid_hook("test", function + 0x83)); // a different offset
	CHECK(!patterns::apply_mid_hook("test", 0));
	CHECK(code == before);
}

// ---- Known mod patches ----

TEST("a mod patch needs its exact file and text")
{
	const std::string anchor =
	    "\tfor _, candidateFolder in ipairs(candidateFolders) do\n\t\t-- Steam and Epic ship the executable in an x64 subfolder";
	for (const auto& name : special_names())
	{
		const auto mod  = new_folder(name) / "plugins" / "NikkelM-Zagreus_Journey";
		const auto file = mod / "Scripts" / "Meta" / "FileHandling.lua";
		std::string out;

		write(file, "start\n" + anchor + "\nend\n");
		CHECK_FOR(h2macos::mod_patches::apply(file.string(), out), name);
		CHECK_FOR(out.starts_with("start\n") && out.ends_with(anchor + "\nend\n") && out.find("Game.macOS.app") != std::string::npos, name);
		CHECK_FOR(read(file) == "start\n" + anchor + "\nend\n", name); // the mod's own file never changes

		write(file, "a different version");
		CHECK_FOR(!h2macos::mod_patches::apply(file.string(), out), name);
		write(file, anchor + "\n" + anchor);
		CHECK_FOR(!h2macos::mod_patches::apply(file.string(), out), name);
		CHECK_FOR(!h2macos::mod_patches::apply((mod / "main.lua").string(), out), name);
	}
}
