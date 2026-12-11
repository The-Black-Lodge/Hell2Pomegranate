// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/lua/module_info.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once
#include "thunderstore/v1/manifest.hpp"
#include <vector>

namespace big
{
	struct module_info
	{
		std::filesystem::path m_path{};
		std::filesystem::path m_folder_path{};
		// Hell2Pomegranate: dev mode (#107). The data folder of a local mod project (the ./plugins_data [[build.copy]]
		// entry). Empty for an installed mod. lua_module uses it for _PLUGIN.plugins_data_mod_folder_path and
		// _PLUGIN.sjson_data_path when it is set. For a local mod that replaces an installed mod, the loader (#109)
		// sets the dev data folder dev_data/<guid> under the application support folder, so the mod reads and
		// writes a persistent copy of the installed data.
		std::filesystem::path m_data_folder_path{};
		// Hell2Pomegranate: dev mode overlay (#111). The project folder of a local mod, the folder with the
		// thunderstore.toml. Empty for an installed mod, so h2_local_mods::is_local_mod reads it as the local flag.
		// The Mod Info window shows it and the "Open Project Folder" action opens it.
		std::filesystem::path m_project_root{};
		// Hell2Pomegranate: dev mode overlay (#111). The lovely patch folders of a local mod (#108), for the Mod
		// Info window. Empty for an installed mod.
		std::vector<std::filesystem::path> m_lovely_dirs{};
		// Hell2Pomegranate: dev mode overlay (#111). The version number of the installed mod a local mod replaced
		// (#107 replace rule). Empty when the local mod has no installed twin. Set by the loader merge
		// (h2_local_mods::merge_local_mods_into_module_map) before the local mod takes the map slot.
		std::string m_replaced_version{};
		std::string m_guid{};
		std::string m_guid_with_version{};
		ts::v1::manifest m_manifest{};
	};
} // namespace big
