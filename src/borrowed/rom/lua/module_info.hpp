// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/lua/module_info.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once
#include "thunderstore/v1/manifest.hpp"

namespace big
{
	struct module_info
	{
		std::filesystem::path m_path{};
		std::filesystem::path m_folder_path{};
		// Hell2Pomegranate: dev mode (#107). The data folder of a local mod project (the ./plugins_data [[build.copy]]
		// entry). Empty for an installed mod. lua_module uses it for _PLUGIN.plugins_data_mod_folder_path and
		// _PLUGIN.sjson_data_path when it is set.
		std::filesystem::path m_data_folder_path{};
		std::string m_guid{};
		std::string m_guid_with_version{};
		ts::v1::manifest m_manifest{};
	};
} // namespace big
