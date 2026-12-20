// Tests for loader code that doesn't need the game: start options, paths, settings, known patterns and mod patches.
#include "test.hpp"

#include "config/config.hpp"
#include "file_manager/file_manager.hpp"
#include "hell2pomegranate/mod_patches.hpp"
#include "hell2pomegranate/mod_path.hpp"
#include "hades2/pdb_symbol_map.hpp"
#include "lua/bindings/memory_known_patterns.hpp"
#include "paths/paths.hpp"
#include "rom/rom.hpp"
#include "version.h"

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
	CHECK(big::paths::get_project_root_folder() == home / "Library" / "Application Support" / "Hell2Pomegranate");
	CHECK(std::filesystem::is_directory(home / "Library" / "Application Support" / "Hell2Pomegranate"));

	for (const auto& name : special_names())
	{
		const auto folder = new_folder(name);
		setenv("rom_modding_root_folder", folder.c_str(), 1);
		CHECK_FOR(big::paths::get_project_root_folder() == folder, name);
		unsetenv("rom_modding_root_folder");

		setenv("HOME", folder.c_str(), 1);
		const auto root = big::paths::get_project_root_folder();
		CHECK_FOR(root == folder / "Library" / "Application Support" / "Hell2Pomegranate" && std::filesystem::is_directory(root), name);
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

static int g_patches         = 0;
static bool g_game_code_ok   = true;
static const char* k_game_error = "The game code is different.";

static lua::memory::known_patterns::mid_hook_result test_patch(uintptr_t)
{
	if (!g_game_code_ok)
	{
		return {false, k_game_error};
	}
	g_patches++;
	return {true, ""};
}

TEST("a mid-function patch needs the exact tested callback")
{
	namespace patterns = lua::memory::known_patterns;
	// SHA-256 of "tested callback\n".
	const char* sha256 = "8813027a582e2108565d1f318417bcec774f0ae4f2480773edce5469a1d5a544";
	const patterns::known_mid_hook hooks[] = {{"test::Function", 0x82, "Author-Mod", "1.0.0", "patches.lua", sha256, 13, 18, test_patch}};
	uintptr_t function = 0x10000;

	for (const auto& name : special_names())
	{
		// A new address each time, because a patch is only made once for each address.
		function += 0x1000;
		big::hades2_symbol_to_address.m_map["test::Function"] = function;
		const auto target = function + 0x82;
		const auto root   = new_folder(name);
		const auto file   = root / "plugins" / "Author-Mod" / "patches.lua";
		write(file, "tested callback\n");
		const patterns::mid_hook_caller right{file.string(), 13, 18};
		const auto error = [&](const patterns::mid_hook_caller& caller, uintptr_t where)
		{
			const auto result = patterns::apply_mid_hook(hooks, "test", where, caller);
			CHECK_FOR(result.applied == result.error.empty(), name);
			return result.error;
		};
		g_patches = 0;

		// Game code that doesn't match gives its own reason, and can be tried again.
		g_game_code_ok = false;
		CHECK_FOR(error(right, target) == k_game_error, name);
		g_game_code_ok = true;
		CHECK_FOR(g_patches == 0, name);

		// The same address, but not the tested callback.
		const auto other = root / "plugins" / "Other-Mod" / "patches.lua";
		write(other, "tested callback\n");
		const auto check_wrong = [&]
		{
			CHECK_FOR(error({other.string(), 13, 18}, target).find("different mod or file") != std::string::npos, name);
			CHECK_FOR(error({(file.parent_path() / "x" / "patches.lua").string(), 13, 18}, target).find("different mod or file") != std::string::npos, name);
			CHECK_FOR(error({"", 13, 18}, target).find("different mod or file") != std::string::npos, name);
			CHECK_FOR(error({"plugins/Author-Mod/patches.lua", 13, 18}, target).find("different mod or file") != std::string::npos, name);
			CHECK_FOR(error({file.string(), 12, 18}, target).find("different from the tested callback") != std::string::npos, name);
			CHECK_FOR(error({file.string(), 13, 19}, target).find("different from the tested callback") != std::string::npos, name);
			write(file, "changed callback\n");
			CHECK_FOR(error(right, target).find("different from the tested file") != std::string::npos, name);
			std::filesystem::remove(file);
			CHECK_FOR(error(right, target).find("cannot read") != std::string::npos, name);
			std::filesystem::create_directories(file);
			CHECK_FOR(error(right, target).find("cannot read") != std::string::npos, name);
			std::filesystem::remove(file);
			write(file, "tested callback\n");
			CHECK_FOR(error(right, target + 1).find("no Mac equivalent") != std::string::npos, name); // a different offset
			CHECK_FOR(error(right, 0).find("no Mac equivalent") != std::string::npos, name);
		};
		check_wrong();
		CHECK_FOR(g_patches == 0, name);

		CHECK_FOR(error(right, target).empty(), name);
		CHECK_FOR(error(right, target).empty(), name);
		CHECK_FOR(g_patches == 1, name); // only once
		check_wrong();                   // a changed callback is still refused after that
		CHECK_FOR(g_patches == 1, name);
	}
}

TEST("the real table refuses other mods and never changes their game code")
{
	namespace patterns = lua::memory::known_patterns;
	std::array<uint32_t, 128> code{};
	const auto before   = code;
	const auto function = (uintptr_t)code.data();
	big::hades2_symbol_to_address.m_map["sgg::Projectile::CheckProjectileImpact"] = function;

	const auto file = new_folder("real") / "plugins" / "zerp-WeaponFusion" / "memory_patches.lua";
	write(file, "-- a different version");
	const auto result = patterns::apply_mid_hook("test", function + 0x82, {file.string(), 13, 18});
	CHECK(!result.applied && result.error.find("different from the tested file") != std::string::npos);
	CHECK(!patterns::apply_mid_hook("test", function + 0x83, {file.string(), 13, 18}).applied);
	CHECK(code == before);
}

TEST("the memory support document matches the loader tables")
{
	namespace patterns = lua::memory::known_patterns;
	const auto json = patterns::support_document_json(HELL2POMEGRANATE_VERSION, "sample");
	CHECK(json.find("\"format\": 1") != std::string::npos);
	CHECK(json.find(std::string("\"hell2pomegranate\": \"") + HELL2POMEGRANATE_VERSION + "\"") != std::string::npos);
	CHECK(json.find("\"commit\": \"sample\"") != std::string::npos);
	CHECK(json.find("\"status\": \"fully_supported\"") != std::string::npos);
	CHECK(json.find("\"status\": \"partly_supported\"") != std::string::npos);
	CHECK(json.find("\"status\": \"unsupported\"") != std::string::npos);
	CHECK(json.find("\"name\": \"dynamic_hook_mid\"") != std::string::npos);
	CHECK(json.find("\"name\": \"patch\"") != std::string::npos);
	CHECK(json.find("sgg::Projectile::CheckProjectileImpact") != std::string::npos);
	CHECK(json.find("sgg::ProjectileManager::Get") != std::string::npos);
	CHECK(json.find("exact_normalised") != std::string::npos);
	CHECK(json.find("zerp-WeaponFusion") != std::string::npos);
	CHECK(json.find("ebffce4a98c26ee034d33538391ec7eb4855cca41d6275d728513594e44fefb1") != std::string::npos);
	CHECK(json.find("\"enforced\"") != std::string::npos);
	CHECK(json.find("\"tested_with\"") != std::string::npos);
	CHECK(json.find("skip_returning_to_owner") != std::string::npos);
	CHECK(json.find("Works") == std::string::npos);

	// The sample must have the same tables as the loader. Its version can be older: scripts/make-release.sh sets the
	// version and commit when it makes the release file, so a new version must not need a change to the sample.
	const auto sample = std::filesystem::path(std::getenv("REPO") ? std::getenv("REPO") : ".") / "data" / "hell2pomegranate-memory-support.sample.json";
	const std::string sample_text = read(sample);
	const std::string key = "\"hell2pomegranate\": \"";
	const auto start = sample_text.find(key);
	CHECK(start != std::string::npos);
	if (start != std::string::npos)
	{
		const auto end = sample_text.find('"', start + key.size());
		CHECK(end != std::string::npos);
		if (end != std::string::npos)
		{
			const std::string sample_version = sample_text.substr(start + key.size(), end - start - key.size());
			CHECK(patterns::support_document_json(sample_version.c_str(), "sample") == sample_text);
		}
	}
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
		CHECK_FOR(hell2pomegranate::mod_patches::apply(file.string(), out), name);
		CHECK_FOR(out.starts_with("start\n") && out.ends_with(anchor + "\nend\n") && out.find("Game.macOS.app") != std::string::npos, name);
		CHECK_FOR(read(file) == "start\n" + anchor + "\nend\n", name); // the mod's own file never changes

		write(file, "a different version");
		CHECK_FOR(!hell2pomegranate::mod_patches::apply(file.string(), out), name);
		write(file, anchor + "\n" + anchor);
		CHECK_FOR(!hell2pomegranate::mod_patches::apply(file.string(), out), name);
		CHECK_FOR(!hell2pomegranate::mod_patches::apply((mod / "main.lua").string(), out), name);
	}
}

TEST("the MelSkin patch replaces the Windows memory code")
{
	const std::string anchor = "local isMicrosoftStore = rom.paths.GameInstall() ~= rom.paths.Ship()";
	for (const auto& name : special_names())
	{
		const auto mod  = new_folder(name) / "plugins" / "zerp-MelSkin";
		const auto file = mod / "memory_patches.lua";
		std::string out;

		write(file, anchor + "\nlocal base_address = rom.memory.get_module_base_address()\n");
		CHECK_FOR(hell2pomegranate::mod_patches::apply(file.string(), out), name);
		const auto skip = out.find("hell2pomegranate.set_animation_hue(name, hue)");
		CHECK_FOR(skip != std::string::npos && skip < out.find(anchor) && out.find("\treturn\nend\n") < out.find(anchor), name);
		CHECK_FOR(out.ends_with(anchor + "\nlocal base_address = rom.memory.get_module_base_address()\n"), name);

		write(file, "a different version");
		CHECK_FOR(!hell2pomegranate::mod_patches::apply(file.string(), out), name);
		CHECK_FOR(!hell2pomegranate::mod_patches::apply((mod / "main.lua").string(), out), name);
		CHECK_FOR(!hell2pomegranate::mod_patches::apply((new_folder(name) / "plugins" / "zerp-MelSkinHelper" / "memory_patches.lua").string(), out), name);
	}
}

TEST("a missing symbol lookup does not add an entry")
{
	const auto before = big::hades2_symbol_to_address.m_map.size();
	const gmAddress missing = big::hades2_symbol_to_address["h2-missing-symbol-test"];
	CHECK(static_cast<std::uint64_t>(missing) == 0);
	CHECK(big::hades2_symbol_to_address.m_map.size() == before);
	CHECK(!big::hades2_symbol_to_address.contains("h2-missing-symbol-test"));
}
