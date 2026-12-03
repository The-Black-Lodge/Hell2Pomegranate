// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/paths_ext.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE). Divergences are marked "Hell2Pomegranate:".
// Hell2Pomegranate: no #pragma once in a .cpp.
#include "paths_ext.hpp"

#include "lua/lua_manager.hpp"
#include "string/string.hpp"
#include <paths/paths.hpp> // Hell2Pomegranate: get_main_module_folder

#include <array>
#include <cstring>

namespace lua::paths_ext
{
	// Hell2Pomegranate: no Microsoft Store detection (.GamingRoot / MicrosoftGame.Config): v1 targets the Steam Mac build.
	bool is_microsoft_store_install(const std::filesystem::path& install_folder)
	{
		return false;
	}

	// Hell2Pomegranate: the executable's folder (Hades II.app/Contents/MacOS) via the main-module seam, not GetModuleFileNameW.
	std::filesystem::path get_game_executable_folder()
	{
		return big::paths::get_main_module_folder();
	}

	// Hell2Pomegranate: Steam only, so the physical install folder is the executable's folder.
	std::filesystem::path get_game_install_folder()
	{
		return get_game_executable_folder();
	}

	// Lua API: Function
	// Table: paths
	// Name: Content
	// Returns: string: Returns the engine-visible Content directory used for game assets and SJSON hook paths, resolving on Microsoft Store to the virtual WindowsApps package Content directory reported by the engine, while rom.paths.GameInstall() should be used for getting the physical executable directory
	std::string hades_Content()
	{
		const auto executable_folder = get_game_executable_folder();
		auto folder                  = executable_folder / "Content";
		std::error_code ec;
		if (!std::filesystem::is_directory(folder / "Game", ec))
		{
			folder = executable_folder.parent_path() / "Content";
		}
		// Hell2Pomegranate: the Mac bundle keeps it in Contents/Resources/Content (neither fallback above finds it).
		if (!std::filesystem::is_directory(folder / "Game", ec))
		{
			folder = executable_folder.parent_path() / "Resources" / "Content";
		}

		return (char*)folder.u8string().c_str();
	}

	// Lua API: Function
	// Table: paths
	// Name: Ship
	// Returns: string: Returns the engine-visible directory containing Hades2.exe, including the virtual WindowsApps package directory on Microsoft Store, while rom.paths.GameInstall() returns the physical directory
	static std::string hades_Ship()
	{
		return (char*)get_game_executable_folder().u8string().c_str();
	}

	// Lua API: Function
	// Table: paths
	// Name: GameInstall
	// Returns: string: Returns the physical directory containing Hades2.exe, including the mutable Xbox/Gaming Services install directory on Microsoft Store, and matches rom.paths.Ship() on Steam and Epic
	static std::string hades_GameInstall()
	{
		return (char*)get_game_install_folder().u8string().c_str();
	}

	void bind(sol::table& state)
	{
		auto ns = state["paths"].get_or_create<sol::table>();

		ns["Content"]     = hades_Content;
		ns["Ship"]        = hades_Ship;
		ns["GameInstall"] = hades_GameInstall;
	}
} // namespace lua::paths_ext
