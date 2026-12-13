// Hell2Pomegranate: the data folders of the game session (#117). See dev_data_session.hpp.
#include "hell2pomegranate/dev_data_session.hpp"

#include "file_manager/file_manager.hpp"
#include "hell2pomegranate/dev_mode.hpp"
#include "hell2pomegranate/mod_path.hpp" // the data path redirect (#117)
#include "logger/logger.hpp"

namespace h2_dev_data
{
	namespace
	{
		session decide()
		{
			session result;
			if (!h2_dev_mode::enabled())
			{
				return result;
			}
			try
			{
				// With no local mods, the decision is empty, but the cleanup warning below still runs.
				const auto& local_mods = h2_local_mods::session_local_mods(h2_dev_mode::include_paths(), h2_dev_mode::exclude_paths());

				const auto plugins_path      = big::g_file_manager.get_project_folder("plugins").get_path();
				const auto plugins_data_path = big::g_file_manager.get_project_folder("plugins_data").get_path();

				// The dev data root (#109). get_project_folder makes the folder when it is missing and throws when a
				// file or a link is in the way. A bad root must not stop the start.
				std::filesystem::path dev_data_root;
				try
				{
					dev_data_root = big::g_file_manager.get_project_folder("dev_data").get_path();
				}
				catch (const std::exception& e)
				{
					LOGF(WARNING,
					     "Dev mode: cannot use the dev data folder: {} The local mods that replace installed mods write into "
					     "the installed mod folders.",
					     e.what());
				}

				result.choices = h2_local_mods::choose_data_folders(local_mods,
				                                                    h2_local_mods::installed_mod_folder_names(plugins_path),
				                                                    plugins_data_path,
				                                                    dev_data_root);
				result.plan    = h2_local_mods::make_data_scan_plan(result.choices);

				// The data path redirect (#117): plugins_data/<guid> changes to the local data folder, so
				// rom.paths.plugins_data()/<guid> and the _PLUGIN data paths give the same folder. This runs at boot,
				// before the Lua state starts, so no Lua call reads the list while it changes.
				auto& redirects = h2_data_redirects();
				redirects.clear();
				const auto data_root = h2_local_mods::clean_data_folder(plugins_data_path).generic_string();
				for (const auto& choice : result.choices)
				{
					if (!choice.folder.empty())
					{
						redirects.push_back({.from = data_root + "/" + choice.guid, .to = choice.folder.generic_string()});
						LOGF(INFO, "Dev mode: paths in {}/{} go to {}.", data_root, choice.guid, choice.folder.generic_string());
					}
				}

				// The cleanup warning (#109): a dev data folder whose mod ID the scan does not know. The loader does
				// not delete it.
				if (!dev_data_root.empty())
				{
					for (const auto& stale_id : h2_local_mods::stale_dev_data_ids(dev_data_root, local_mods))
					{
						LOGF(WARNING,
						     "Dev mode: the dev data folder {} has no local mod in the scan. Delete the folder by hand when the mod is gone.",
						     stale_id);
					}
				}
			}
			catch (const std::exception& e)
			{
				LOGF(ERROR, "Dev mode: cannot decide the data folders of the local mods: {}", e.what());
				result = {};
			}
			return result;
		}
	} // namespace

	const session& current()
	{
		static const session instance = decide(); // thread safe: a function-local static is made one time
		return instance;
	}
} // namespace h2_dev_data
