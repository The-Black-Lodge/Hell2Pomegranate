// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/lua/lua_manager.cpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#include "lua_manager.hpp"

#include "bindings/gui.hpp"
#include "bindings/imgui.hpp"
#include "bindings/log.hpp"
#include "lua/bindings/memory.hpp" // Hell2Pomegranate: rom.memory comes from a platform seam (Unsupported API)
#include <spawn.h> // Hell2Pomegranate: for "Open Mod Folder"
#include "bindings/path.hpp"
#include "threads/util.hpp"
#include "bindings/paths.hpp"
#include "bindings/toml/toml_lua.hpp"
#include "bindings/toml_v2/toml_lua_v2.hpp"
#include "directory_watcher/directory_watcher.hpp"
#include "file_manager/file_manager.hpp"
#include "fatal.h" // Hell2Pomegranate
#include "logger/logger.hpp"
#include "hell2pomegranate/crash_lua.hpp" // Hell2Pomegranate: crash reports (#81)
#include "hell2pomegranate/dev_mode.hpp"  // Hell2Pomegranate: dev mode (#107)
#include "hell2pomegranate/local_mods.hpp" // Hell2Pomegranate: the local mod scan (#107)
#include "hell2pomegranate/lovely_rebuild.hpp" // Hell2Pomegranate: the lovely rebuild flag (#108 "Hot reload")
#include "hell2pomegranate/dev_mode_status.hpp" // Hell2Pomegranate: the dev mode overlay status (#111)
#include "hell2pomegranate/project_writes.hpp" // Hell2Pomegranate: the project folder write warning (#116)
#include "string/string.hpp"

#include <deque>

namespace big
{
	std::optional<module_info> lua_manager::get_module_info(const std::filesystem::path& module_path)
	{
		constexpr auto thunderstore_manifest_json_file_name = "manifest.json";
		std::filesystem::path manifest_path;
		std::filesystem::path current_folder = module_path.parent_path();
		std::filesystem::path root_folder    = g_file_manager.get_base_dir();
		while (true)
		{
			if (current_folder == root_folder)
			{
				break;
			}

			const auto potential_manifest_path = current_folder / thunderstore_manifest_json_file_name;
			if (std::filesystem::exists(potential_manifest_path))
			{
				manifest_path = potential_manifest_path;
				break;
			}

			if (current_folder.has_parent_path())
			{
				current_folder = current_folder.parent_path();
			}
			else
			{
				break;
			}
		}

		if (!std::filesystem::exists(manifest_path))
		{
			LOG(WARNING) << "No manifest path, can't load " << reinterpret_cast<const char*>(module_path.u8string().c_str());
			return {};
		}

		ts::v1::manifest manifest;
		try
		{
			std::ifstream manifest_file(manifest_path);
			nlohmann::json manifest_json = nlohmann::json::parse(manifest_file, nullptr, false, true);

			manifest = manifest_json.get<ts::v1::manifest>();

			manifest.version = semver::version::parse(manifest.version_number);
		}
		catch (const std::exception& e)
		{
			LOG(ERROR) << "Failed reading manifest.json: " << e.what();
			return {};
		}

		for (const auto& dep : manifest.dependencies)
		{
			const auto splitted = big::string::split(dep, '-');
			if (splitted.size() == 3)
			{
				manifest.dependencies_no_version_number.push_back(splitted[0] + '-' + splitted[1]);
			}
			else
			{
				LOG(ERROR) << "Invalid dependency string " << dep << " inside the following manifest: " << manifest_path << ". Example format: AuthorName-ModName-1.0.0";
			}
		}

		for (const auto& dep : manifest.rom_soft_deps)
		{
			const auto splitted = big::string::split(dep, '-');
			if (splitted.size() == 3)
			{
				manifest.rom_soft_deps_no_version_number.push_back(splitted[0] + '-' + splitted[1]);
			}
			else
			{
				LOG(ERROR) << "Invalid soft dependency string " << dep << " inside the following manifest: " << manifest_path << ". Example format: AuthorName-ModName-1.0.0";
			}
		}

		std::string folder_name = (char*)current_folder.filename().u8string().c_str();
		const auto sep_count    = std::ranges::count(folder_name, '-');
		if (sep_count != 1)
		{
			LOGF(ERROR,
			     "Bad folder name ({}) for the following mod: {}. Should be the following format: AuthorName-ModName",
			     folder_name,
			     manifest.name);
		}

		if (sep_count > 1)
		{
			auto remove_extra_separators = [](std::string& input)
			{
				size_t sep_count = 0;
				for (size_t i = 0; i < input.size(); i++)
				{
					if (input[i] == '-')
					{
						sep_count++;

						// is second '-' separator
						if (sep_count == 2)
						{
							input.resize(i);
							LOG(WARNING) << "Using folder name as " << input;
							return;
						}
					}
				}
			};

			remove_extra_separators(folder_name);
		}

		const std::string guid = folder_name;
		return {{
		    .m_path              = module_path,
		    .m_folder_path       = current_folder,
		    .m_guid              = guid,
		    .m_guid_with_version = guid + "-" + manifest.version_number,
		    .m_manifest          = manifest,
		}};
	}

	// Hell2Pomegranate: dev mode (#107). Merges the local mods into the installed mod map. The scan (the pure seam
	// in src/seams/hell2pomegranate/local_mods.cpp) already skipped the bad project folders with a log line, and it
	// sorted the result by mod ID. The merge itself is the pure seam merge_local_mods_into_module_map, so the tests
	// check the replace rule without the game. A local mod replaces an installed mod with the same guid: the map
	// entry is overwritten, so the installed mod does not load. The installed-mod scan above is unchanged.
	// Hell2Pomegranate: dev mode (#109). A local mod that replaces an installed mod also gets a dev data folder:
	// a persistent copy of the installed plugins_data/<guid> folder under the dev data root. The mod reads and
	// writes the copy, and the installed folder stays untouched. The copy runs only when the folder does not
	// exist. The loader deletes nothing. A project with its own ./plugins_data entry keeps that entry (#109 review fix).
	void lua_manager::load_local_mods(std::map<std::string, module_info>& module_guid_to_module_info)
	{
		if (!h2_dev_mode::enabled())
		{
			return;
		}

		// One scan per session (review fix): the lovely init (hades2/lovely.cpp) calls session_local_mods first and
		// shares this result, and the hot reload rebuild reuses it. The watcher below watches m_local_mods.
		m_local_mods = h2_local_mods::session_local_mods(h2_dev_mode::from_paths(), h2_dev_mode::exclude_paths());

		// Hell2Pomegranate: the project folder write warning (#116). The io, os, and rom write functions check
		// their targets against these project folders and write a warning in the log. They do not stop a write.
		{
			std::vector<h2_project_writes::project> projects;
			for (const auto& local_mod : m_local_mods)
			{
				projects.push_back({.guid = local_mod.guid, .root = local_mod.root});
			}
			h2_project_writes::session_tracker().set_projects(std::move(projects));
		}

		// Hell2Pomegranate: the dev data root (#109). get_project_folder makes the folder when it is missing and
		// throws when a file or a link is in the way. A bad root must not stop the start, so the local mods keep
		// their old data paths when it fails.
		std::filesystem::path dev_data_root;
		bool dev_data_ready = false;
		try
		{
			dev_data_root  = g_file_manager.get_project_folder("dev_data").get_path();
			dev_data_ready = true;
		}
		catch (const std::exception& e)
		{
			LOG(WARNING) << "Dev mode: cannot use the dev data folder: " << e.what()
			             << " The local mods keep their old data paths and can write into the installed mod folders.";
		}

		if (dev_data_ready)
		{
			for (auto& local_mod : m_local_mods)
			{
				// The dev data folder is for a replaced local mod only: it copies the installed data of that mod.
				// A new mod keeps the data paths from the scan (the ./plugins_data entry or none).
				if (!module_guid_to_module_info.contains(local_mod.guid))
				{
					continue;
				}
				// The project data entry wins (review fix): a project with its own ./plugins_data entry keeps
				// that entry, so the loader does not replace the project data with a copy of the installed data.
				if (!local_mod.module_info.m_data_folder_path.empty())
				{
					LOG(INFO) << "Dev mode: the local mod " << local_mod.guid << " keeps its project data folder "
					          << reinterpret_cast<const char*>(
					                 local_mod.module_info.m_data_folder_path.u8string().c_str())
					          << ".";
					continue;
				}
				const auto installed_data = m_plugins_data_folder.get_path() / local_mod.guid;
				const auto dev_folder     = h2_local_mods::dev_data_folder(dev_data_root, local_mod.guid);
				std::string problem;
				const auto result =
				    h2_local_mods::ensure_dev_data_folder(installed_data, dev_data_root, local_mod.guid, problem);
				switch (result)
				{
				case h2_local_mods::dev_data_result::copied:
					LOG(INFO) << "Dev mode: the local mod " << local_mod.guid << " reads and writes its data in "
					          << reinterpret_cast<const char*>(dev_folder.u8string().c_str()) << ".";
					break;
				case h2_local_mods::dev_data_result::already_exists:
					LOG(INFO) << "Dev mode: the local mod " << local_mod.guid << " keeps its dev data folder "
					          << reinterpret_cast<const char*>(dev_folder.u8string().c_str()) << ".";
					break;
				case h2_local_mods::dev_data_result::no_installed_data:
					LOG(INFO) << "Dev mode: the local mod " << local_mod.guid
					          << " had no installed data folder, so it gets an empty dev data folder "
					          << reinterpret_cast<const char*>(dev_folder.u8string().c_str()) << ".";
					break;
				case h2_local_mods::dev_data_result::failed:
					LOG(WARNING) << "Dev mode: the dev data folder of " << local_mod.guid << " is not ready: "
					             << problem << " The mod writes into the installed mod data folder "
					             << reinterpret_cast<const char*>(installed_data.u8string().c_str()) << ".";
					continue; // the merge below keeps the old data path, plugins_data/<guid>
				}
				// The dev data folder is the data folder from here, so lua_module and the sjson overlay point
				// _PLUGIN.plugins_data_mod_folder_path and _PLUGIN.sjson_data_path at it.
				local_mod.module_info.m_data_folder_path = dev_folder;
			}

			// The cleanup warning (#109): a dev data folder whose mod ID the scan does not know. The loader does
			// not delete it. The dev deletes the folder by hand.
			for (const auto& stale_id : h2_local_mods::stale_dev_data_ids(dev_data_root, m_local_mods))
			{
				LOG(WARNING) << "Dev mode: the dev data folder " << stale_id
				             << " has no local mod in the scan. Delete the folder by hand when the mod is gone.";
			}
		}

		const auto& local_mods = m_local_mods;
		if (local_mods.empty())
		{
			return;
		}

		const auto replaced = h2_local_mods::merge_local_mods_into_module_map(module_guid_to_module_info, local_mods);
		for (const auto& guid : replaced)
		{
			LOG(INFO) << "Dev mode: the local mod replaces the installed mod " << guid
			          << ". The installed mod does not load.";
		}

		for (const auto& local_mod : local_mods)
		{
			const auto& info = local_mod.module_info;
			LOG(INFO) << "Dev mode: loading the local mod " << info.m_guid_with_version << " from "
			          << reinterpret_cast<const char*>(local_mod.root.u8string().c_str());
		}
	}

	lua_manager::lua_manager(lua_State* game_lua_state, std::string_view version_number, folder config_folder, folder plugins_data_folder, folder plugins_folder, on_lua_state_init_t on_lua_state_init, get_env_for_module_t get_env_for_module) :
	    m_state(game_lua_state),
	    m_version_number(version_number),
	    m_config_folder(config_folder),
	    m_plugins_data_folder(plugins_data_folder),
	    m_plugins_folder(plugins_folder),
	    m_on_lua_state_init(on_lua_state_init),
	    m_get_env_for_module(get_env_for_module)
	{
		g_lua_manager = this;
	}

	lua_manager::~lua_manager()
	{
		lua::window::serialize();

		unload_all_modules();

		g_lua_manager = nullptr;
	}

	void lua_manager::init_file_watcher(const std::filesystem::path& directory)
	{
		std::thread(
		    [directory]
		    {
			    big::threads::g_rom_thread_ids.insert(GetCurrentThreadId());

			    std::deque<big::directory_watcher> watchers;
			    watchers.emplace_back(directory);
			    for (const auto& entry : std::filesystem::recursive_directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied | std::filesystem::directory_options::follow_directory_symlink))
			    {
				    if (!entry.is_directory())
				    {
					    continue;
				    }

				    watchers.emplace_back(entry.path());
			    }

			    while (g_lua_manager)
			    {
				    bool any_hot_reloading_this_frame = false;

				    for (auto& watcher : watchers)
				    {
					    auto modified_files = watcher.check();
					    for (const auto& file_path : modified_files)
					    {
						    auto fullPath = file_path.wstring();
						    if (fullPath.ends_with(L".lua") && !g_lua_manager->m_to_reload_duplicate_checker_2.contains(fullPath))
						    {
							    const auto mod_info = get_module_info(fullPath);
							    if (mod_info.has_value())
							    {
								    g_lua_manager->m_to_reload_duplicate_checker_2.insert(fullPath);

								    std::scoped_lock l(g_lua_manager->m_module_lock);
								    for (const auto& mod : g_lua_manager->m_modules)
								    {
									    if (mod->guid() == mod_info->m_guid
									        && !g_lua_manager->m_to_reload_duplicate_checker.contains(mod->guid()))
									    {
										    std::scoped_lock l(g_lua_manager->m_to_reload_lock);
										    g_lua_manager->m_to_reload_queue.push(mod.get());
										    g_lua_manager->m_to_reload_duplicate_checker.insert(mod->guid());

											any_hot_reloading_this_frame = true;

										    break;
									    }
								    }
							    }
						    }
					    }
				    }

					if (any_hot_reloading_this_frame)
					{
					    g_lua_manager->m_hot_reloading_generation_count++;
					}

				    using namespace std::chrono_literals;
				    std::this_thread::sleep_for(500ms);
			    }
		    })
		    .detach();
	}
	// Hell2Pomegranate: dev mode (#107 "Hot reload", #108 "Hot reload"). Watches the folders of the loaded local
	// mods, like init_file_watcher does for the installed plugins folder. Per mod it watches the scripts folder and
	// the two patch locations of every other lovely folder the lovely init gets (<dir>/lovely and <dir>/lovely.toml,
	// the review pass 2 fix: the watch does not read the rest of the project). The rules from the issues:
	// a .lua change routes through the existing reload queue (m_to_reload_queue, drained on the game thread by
	// process_file_watcher_queue); a lovely.toml, lovely/*.toml or .lovelyignore change only sets the rebuild flag,
	// because PATCH_TABLE is static mut inside lovely-lib and the game thread runs the rebuild. The watch never
	// follows links (the snapshot seam skips them) and only reads.
	void lua_manager::init_local_mods_file_watcher()
	{
		// The game can make its Lua manager again, and each one calls this. Take a new generation first, also when
		// there are no local mods, so the watcher of an older manager stops and each change is handled one time.
		const auto generation = h2_local_mods::start_watcher_generation();

		if (m_local_mods.empty())
		{
			return;
		}

		struct watched_mod
		{
			std::string guid;
			h2_local_mods::mod_watch_targets targets; // the watch targets from the seam
			h2_local_mods::local_mod_watch snapshot;  // the last snapshot that could be read
			std::string last_problem;                 // logged one time, not on every poll
		};

		std::vector<watched_mod> watched;
		watched.reserve(m_local_mods.size());
		for (const auto& mod : m_local_mods)
		{
			// The watch targets come from the seam: the scripts folder, and only <dir>/lovely and
			// <dir>/lovely.toml for each lovely patch folder outside it. The watch does not read the rest of the
			// project, such as .git or the build output. A missing patch path is empty, not a problem, so a
			// deleted or new patch file is a change.
			watched_mod w;
			w.guid     = mod.guid;
			w.targets  = h2_local_mods::watch_targets_for_mod(mod.scripts_dir, mod.lovely_dirs);
			w.snapshot = h2_local_mods::snapshot_local_mod_watch(w.targets);
			watched.push_back(std::move(w));
		}

		std::thread(
		    [watched = std::move(watched), generation]() mutable
		    {
			    big::threads::g_rom_thread_ids.insert(GetCurrentThreadId());

			    while (g_lua_manager && h2_local_mods::is_current_watcher_generation(generation))
			    {
				    for (auto& w : watched)
				    {
					    if (!h2_local_mods::is_current_watcher_generation(generation))
					    {
						    break; // a newer watcher started; it handles the changes from now on
					    }
					    auto after = h2_local_mods::snapshot_local_mod_watch(w.targets);

					    // A snapshot that cannot be read does not replace the last good one. When the folder can
					    // be read again, the compare uses the last good snapshot, so no change is lost. Log each
					    // problem one time, not two times each second.
					    if (!after.problem.empty())
					    {
						    if (after.problem != w.last_problem)
						    {
							    LOGF(WARNING, "Dev mode: {} The local mod {} keeps its last watch state.", after.problem, w.guid);
							    w.last_problem = after.problem;
							    h2_dev_mode_status::record_problem(w.guid, after.problem); // Hell2Pomegranate: the overlay shows the problem of this mod (#111)
						    }
						    continue;
					    }
					    if (!w.last_problem.empty())
					    {
						    LOGF(INFO, "Dev mode: the watched folders of the local mod {} can be read again.", w.guid);
						    w.last_problem.clear();
						    h2_dev_mode_status::record_problem(w.guid, ""); // Hell2Pomegranate: the overlay clears the problem line of this mod (#111)
					    }

					    bool lua_changed              = false;
					    bool lovely_changed           = false;
					    std::vector<std::string> changed_names;
					    if (h2_local_mods::compare_local_mod_watch(w.snapshot, after, lua_changed, lovely_changed, changed_names))
					    {
						    if (lovely_changed)
						    {
							    h2_lovely_rebuild::request(); // The game thread runs the rebuild (#108).
							    LOGF(INFO, "Dev mode: the lovely patch files of the local mod {} changed; asking for a patch table rebuild.", w.guid);
						    }
						    if (lua_changed)
						    {
							    LOGF(INFO, "Dev mode: the scripts of the local mod {} changed; queueing the mod for reload.", w.guid);
							    std::scoped_lock l(g_lua_manager->m_module_lock);
							    for (const auto& mod : g_lua_manager->m_modules)
							    {
								    if (mod->guid() == w.guid && !g_lua_manager->m_to_reload_duplicate_checker.contains(w.guid))
								    {
									    std::scoped_lock l2(g_lua_manager->m_to_reload_lock);
									    g_lua_manager->m_to_reload_queue.push(mod.get());
									    g_lua_manager->m_to_reload_duplicate_checker.insert(w.guid);
									    g_lua_manager->m_hot_reloading_generation_count++;
									    h2_dev_mode_status::record_reload(w.guid); // Hell2Pomegranate: the overlay shows the last reload (#111). The status mutex is a leaf, so this is safe under the module locks.
									    break;
								    }
							    }
						    }
					    }
					    w.snapshot = std::move(after);
				    }

				    using namespace std::chrono_literals;
				    std::this_thread::sleep_for(500ms);
			    }
		    })
		    .detach();
	}

	void lua_manager::process_file_watcher_queue()
	{
		// Hell2Pomegranate: dev mode (#108 "Hot reload"). The local mod watcher thread sets the flag; the game thread
		// rebuilds the lovely patch table here. The rebuild reads the plugins folder and the local mod folders, so it
		// must not run while the reload loop below mutates modules: do it before the loop takes the locks.
		h2_lovely_rebuild::rebuild_if_requested();
		{
			std::scoped_lock l(m_to_reload_lock);
			bool entered = false;
			while (m_to_reload_queue.size())
			{
				entered = true;

				std::scoped_lock l(m_module_lock);

				auto& mod = m_to_reload_queue.front();

				mod->cleanup();
				mod->load_and_call_plugin(m_state);

				m_to_reload_queue.pop();
			}

			if (entered)
			{
				std::scoped_lock modules(m_module_lock);
				update_crash_mod_list(); // Hell2Pomegranate: a reload can change a version (#81)
				m_to_reload_duplicate_checker.clear();
				m_to_reload_duplicate_checker_2.clear();
			}
		}
		{
			std::lock_guard<std::mutex> lock(m_to_do_file_callback_lock);
			while (m_to_do_file_callback_queue.size())
			{
				std::scoped_lock l(m_module_lock);
				
				auto [mdl, directory, file_name, timestamp] = m_to_do_file_callback_queue.front();

				std::shared_lock lock(mdl->m_file_watcher_mutex);

				auto callbacks = mdl->m_data.m_file_watchers.find(directory);
				if (callbacks != mdl->m_data.m_file_watchers.end())
				{
					for (const auto& cb : callbacks->second)
					{
						cb(file_name, timestamp);
					}
				}

				m_to_do_file_callback_queue.pop();
			}
		}
	}

	static std::optional<sol::environment> get_env_from_lua_state(lua_State* L)
	{
		// logs commented out, users might get confused otherwise.

		lua_Debug info;
		int level          = 1;
		int pre_stack_size = lua_gettop(L);
		if (lua_getstack(L, level, &info) != 1)
		{
			//LOG(ERROR) << "error: unable to traverse the stack";
			lua_settop(L, pre_stack_size);
			return {};
		}
		if (lua_getinfo(L, "fnluS", &info) == 0)
		{
			//LOG(ERROR) << "manually -- error: unable to get stack "
			//"information";
			lua_settop(L, pre_stack_size);
			return {};
		}

		sol::function f(L, -1);
		sol::environment env(sol::env_key, f);
		if (!env.valid())
		{
			//LOG(ERROR) << "manually -- error: no environment to get";
			lua_settop(L, pre_stack_size);
			return {};
		}

		return env;
	}

	// https://sol2.readthedocs.io/en/latest/exceptions.html
	static int exception_handler(lua_State* L, sol::optional<const std::exception&> maybe_exception, sol::string_view description)
	{
		// L is the lua state, which you can wrap in a state_view if necessary
		// maybe_exception will contain exception, if it exists
		// description will either be the what() of the exception or a description saying that we hit the general-case catch(...)
		if (maybe_exception)
		{
			const std::exception& ex = *maybe_exception;
			LOG(ERROR) << ex.what();
		}
		else
		{
			LOG(ERROR) << description;
		}
		Logger::FlushQueue();

		const auto opt_env = get_env_from_lua_state(L);
		if (opt_env.has_value())
		{
			const auto mod = lua_module::this_from(opt_env.value());
			if (mod)
			{
				mod->m_error_count++;
			}
		}

		// you must push 1 element onto the stack to be
		// transported through as the error object in Lua
		// note that Lua -- and 99.5% of all Lua users and libraries -- expects a string
		// so we push a single string (in our case, the description of the error)
		return sol::stack::push(L, description);
	}

	static void panic_handler(sol::optional<std::string> maybe_msg)
	{
		// Hell2Pomegranate: show an alert, then stop. Upstream lets Lua abort with no window.
		std::string text = "Lua is in a panic state and will now stop the application";
		if (maybe_msg)
		{
			text += ": ";
			text += maybe_msg.value();
		}
		LOG(ERROR) << text;
		Logger::FlushQueue();
		// Hell2Pomegranate: write a crash report (#81). This handler does not get the lua_State, so no traceback.
		h2_crash_report_lua_panic(nullptr, maybe_msg ? maybe_msg->c_str() : nullptr);
		h2_fatal_stop(text.c_str());
	}

	static int traceback_error_handler(lua_State* L)
	{
		std::string msg = "An unknown error has triggered the error handler";

		sol::optional<sol::string_view> maybetopmsg = sol::stack::unqualified_check_get<sol::string_view>(L, 1, &sol::no_panic);
		if (maybetopmsg)
		{
			const sol::string_view& topmsg = maybetopmsg.value();
			msg.assign(topmsg.data(), topmsg.size());
		}

		luaL_traceback(L, L, msg.c_str(), 1);
		sol::optional<sol::string_view> maybetraceback = sol::stack::unqualified_check_get<sol::string_view>(L, -1, &sol::no_panic);
		if (maybetraceback)
		{
			const sol::string_view& traceback = maybetraceback.value();
			msg.assign(traceback.data(), traceback.size());
		}

		const auto opt_env = get_env_from_lua_state(L);
		if (opt_env.has_value())
		{
			const auto mod = lua_module::this_from(opt_env.value());
			if (mod)
			{
				mod->m_error_count++;
			}
		}

		LOG(ERROR) << msg;

		return sol::stack::push(L, msg);
	}

	void lua_manager::init_lua_state()
	{
		m_state.set_exception_handler(exception_handler);
		m_state.set_panic(sol::c_call<decltype(&panic_handler), &panic_handler>);
		lua_CFunction traceback_function = sol::c_call<decltype(&traceback_error_handler), &traceback_error_handler>;
		sol::protected_function::set_default_handler(sol::object(m_state.lua_state(), sol::in_place, traceback_function));

		init_lua_api();
	}

	void lua_manager::init_lua_api()
	{
		sol::table global_table = m_state.globals();
		sol::table lua_ext = rom::g_lua_api_namespace.size() ? m_state.create_named_table(rom::g_lua_api_namespace) : global_table;

		sol::table _rom = lua_ext.create_named("_ROM");

		// Lua API: Function
		// Table: _ROM
		// Name: version
		// Returns: string: The version of the mod loader.

		_rom["version"] = m_version_number;

		sol::table mods = lua_ext.create_named("mods");

		// Lua API: Function
		// Table: mods
		// Name: loading_order
		// Returns: table<int, string>: Table containing the order in which mods are loaded by the mod loader.

		// TODO: This is not normal!!!
		// Using as_table seems to be broken for some reason when not under luajit???
#ifdef LUA_USE_LUAJIT
		mods["loading_order"] = sol::as_table(std::ref(g_lua_manager->m_modules_loading_order));
#else
		mods["loading_order"] = std::ref(g_lua_manager->m_modules_loading_order);
#endif

		// Lua API: Function
		// Table: mods
		// Name: on_all_mods_loaded
		// Param: callback: function: callback that will be called once all mods are loaded. The callback function should match signature func()
		// Registers a callback that will be called once all mods are loaded. Will be called instantly if mods are already loaded and that you are just hot-reloading your mod.
		mods["on_all_mods_loaded"] = [](sol::protected_function cb, sol::this_environment env)
		{
			big::lua_module* mdl = big::lua_module::this_from(env);
			if (mdl)
			{
				mdl->m_data.m_on_all_mods_loaded_callbacks.push_back(cb);
			}
		};

		// Let's keep that list sorted the same as the solution file explorer
		lua::toml_lua::bind(lua_ext);
		lua::toml_lua_v2::bind(lua_ext);
		lua::gui::bind(lua_ext);
		lua::imgui::bind(lua_ext);
		lua::log::bind(m_state, lua_ext);
		lua::memory::bind(lua_ext);
		lua::path::bind(lua_ext);
		lua::paths::bind(lua_ext);

		if (m_on_lua_state_init)
		{
			m_on_lua_state_init(m_state, lua_ext);
		}
	}

	static void imgui_text(const char* fmt, const std::string& str)
	{
		if (str.size())
		{
			ImGui::Text(fmt, str.c_str());
		}
	}

	// Hell2Pomegranate: shows or hides a mod window (lua::window::is_open, set by ImGui.Begin). A window that opens
	// is also brought to the front.
	static void set_mod_window_open(const std::string& window_name, bool& is_window_open, bool open)
	{
		is_window_open = open;
		if (open)
		{
			ImGui::SetWindowCollapsed(window_name.c_str(), false);
			ImGui::SetWindowFocus(window_name.c_str());
		}
	}

	// Hell2Pomegranate: Hell2Modding's "Windows" menu (src/gui/gui.cpp:349-390), in the mod's own menu. One checkbox
	// for each window, and Open All and Close All if there is more than one. Nothing until the mod draws a window.
	static void draw_mod_window_items(const std::string& guid)
	{
		const auto windows = lua::window::is_open.find(guid);
		if (windows == lua::window::is_open.end() || windows->second.empty())
		{
			return;
		}
		bool changed = false;
		if (windows->second.size() > 1)
		{
			if (ImGui::Button("Open All"))
			{
				for (auto& [window_name, is_window_open] : windows->second)
				{
					set_mod_window_open(window_name, is_window_open, true);
				}
				changed = true;
			}
			ImGui::SameLine();
			if (ImGui::Button("Close All"))
			{
				for (auto& [window_name, is_window_open] : windows->second)
				{
					set_mod_window_open(window_name, is_window_open, false);
				}
				changed = true;
			}
		}
		for (auto& [window_name, is_window_open] : windows->second)
		{
			bool open = is_window_open;
			if (ImGui::Checkbox(window_name.c_str(), &open))
			{
				set_mod_window_open(window_name, is_window_open, open);
				changed = true;
			}
		}
		if (changed)
		{
			lua::window::serialize();
		}
	}

	void lua_manager::draw_menu_bar_callbacks()
	{
		std::scoped_lock guard(m_module_lock);

		for (const auto& module : m_modules)
		{
			bool has_errors = module->m_error_count > 0;
			// Hell2Pomegranate: dev mode overlay (#111). A local mod project gets the "[local]" tag, in amber while
			// it has no errors. The red error color wins over the amber tag.
			const bool is_local = h2_local_mods::is_local_mod(module->info());
			const bool tinted = has_errors || is_local;
			if (tinted)
			{
				ImGui::PushStyleColor(ImGuiCol_Text, has_errors ? ImVec4(1.0f, 0.0f, 0.0f, 1.0f) : ImVec4(1.0f, 0.75f, 0.0f, 1.0f));
			}

			// Hell2Pomegranate: the "##" part keeps the guid as the menu ID, so the ID does not change with the tag.
			const std::string label = h2_local_mods::mod_menu_label(module->guid(), is_local);
			const std::string menu_id = label + "##" + module->guid();

			if (ImGui::BeginMenu(menu_id.c_str()))
			{
				// Hell2Pomegranate: pop the tint (red or amber) here, so the menu items keep the normal text color.
				if (tinted)
				{
					ImGui::PopStyleColor();
				}

				// Hell2Pomegranate: like upstream, the error count shows only for a mod with errors. A local mod
				// with 0 errors keeps its amber tag, but it has no error line.
				if (has_errors)
				{
					ImGui::Text("Error Count: %d (Hover for more details)", module->m_error_count);
					if (ImGui::IsItemHovered())
					{
						ImGui::SetTooltip("The mod produced %d errors. It may not work correctly. If it still works as "
						                  "expected, feel free to ignore this warning.",
						                  module->m_error_count);
					}
				}

				if (ImGui::BeginMenu("Mod Info"))
				{
					// Hell2Pomegranate: wrap the text. Upstream draws it on one line, so a long description makes the
					// menu as wide as the text, and it covers the other menus.
					ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 45.0f);
					const auto& manifest = module->manifest();
					imgui_text("Version: %s", manifest.version_number);
					imgui_text("Website URL: %s", manifest.website_url);
					imgui_text("Description: %s", manifest.description);

					// Hell2Pomegranate: dev mode overlay (#111). A local mod shows where its project folders are and which
					// installed version it replaces. Installed mods show none of this. imgui_text draws only a non-empty
					// string, so the data folder and the replaced version pass only when they are set. Each lovely folder
					// gets its own line.
					if (is_local)
					{
						const auto& info = module->info();
						ImGui::Text("Source: local project");
						imgui_text("Project folder: %s", info.m_project_root.string());
						imgui_text("Scripts folder: %s", info.m_folder_path.string());
						imgui_text("Data folder: %s", info.m_data_folder_path.string());
						for (const auto& dir : info.m_lovely_dirs)
						{
							imgui_text("Lovely folder: %s", dir.string());
						}
						imgui_text("Replaces installed version: %s", info.m_replaced_version);
					}

					if (!manifest.dependencies.empty())
					{
						int i = 0;
						for (const auto& dependency : manifest.dependencies)
						{
							imgui_text(std::format("Dependency[{}]: %s", i++).c_str(), dependency);
						}
					}

					ImGui::PopTextWrapPos(); // Hell2Pomegranate
					ImGui::EndMenu();
				}

				// Hell2Pomegranate: the mod's windows (Hell2Modding has them in a separate "Windows" menu).
				draw_mod_window_items(module->guid());

				for (const auto& element : module->m_data.m_menu_bar_callbacks)
				{
					element->draw();
				}

				// Hell2Pomegranate: the last item in the menu. Upstream puts it before the mod's own items.
				if (ImGui::Button("Open Mod Folder"))
				{
					// Hell2Pomegranate: Finder via `open <folder>` (posix_spawn, no shell) instead of _wsystem("explorer ...").
					const std::string folder = module->path().parent_path().string();
					const char* argv[]       = {"/usr/bin/open", folder.c_str(), nullptr};
					pid_t pid;
					posix_spawn(&pid, argv[0], nullptr, nullptr, (char* const*)argv, nullptr);
				}

				// Hell2Pomegranate: dev mode overlay (#111). For a local mod, this opens the project folder (the folder
				// with the thunderstore.toml) in Finder. Same `open` pattern as above, no shell.
				if (is_local)
				{
					if (ImGui::Button("Open Project Folder"))
					{
						const std::string folder = module->info().m_project_root.string();
						const char* argv[]       = {"/usr/bin/open", folder.c_str(), nullptr};
						pid_t pid;
						posix_spawn(&pid, argv[0], nullptr, nullptr, (char* const*)argv, nullptr);
					}
				}

				ImGui::EndMenu();
			}
			else if (tinted)
			{
				ImGui::PopStyleColor();
			}
		}
	}

	// Hell2Pomegranate: Hell2Modding's "Windows" menu (src/gui/gui.cpp:349-390): one submenu for each loaded mod that
	// has windows. The mod menus show the same items.
	void lua_manager::draw_windows_menu()
	{
		std::scoped_lock guard(m_module_lock);

		for (const auto& module : m_modules)
		{
			const auto windows = lua::window::is_open.find(module->guid());
			if (windows == lua::window::is_open.end() || windows->second.empty())
			{
				continue;
			}
			if (ImGui::BeginMenu(module->guid().c_str()))
			{
				draw_mod_window_items(module->guid());
				ImGui::EndMenu();
			}
		}
	}

	void lua_manager::always_draw_independent_gui()
	{
		std::scoped_lock guard(m_module_lock);

		for (const auto& module : m_modules)
		{
			if (!module->m_data.m_always_draw_independent_gui.empty())
			{
				h2_crash_note_lua(module->guid().c_str(), "GUI (always drawn)"); // Hell2Pomegranate (#81)
			}
			for (const auto& element : module->m_data.m_always_draw_independent_gui)
			{
				element->draw();
			}
		}
	}

	void lua_manager::draw_independent_gui()
	{
		std::scoped_lock guard(m_module_lock);

		for (const auto& module : m_modules)
		{
			if (!module->m_data.m_independent_gui.empty())
			{
				h2_crash_note_lua(module->guid().c_str(), "GUI"); // Hell2Pomegranate (#81)
			}
			for (const auto& element : module->m_data.m_independent_gui)
			{
				element->draw();
			}
		}
	}

	// Hell2Pomegranate: the dynamic-hook dispatch functions (dynamic_hook_*_callbacks, to_lua, get_existing_dynamic_hook)
	// are cut: rom.memory dynamic hooks are an Unsupported API on macOS (ADR 0003).

	// Hell2Pomegranate: crash reports (#81).
	void lua_manager::update_crash_mod_list()
	{
		std::string text;
		// Hell2Pomegranate: dev mode overlay (#111). The first line marks a dev mode session, so a crash report
		// from a dev session never looks like a normal game report. The rule is the same as the DEV MODE menu:
		// dev mode is on, or a loaded mod is local. h2_dev_mode::enabled() reads the config file on each call, so
		// the user can set DevMode = false while the game runs, but the local mods stay loaded until the restart.
		// A report with [local] lines must always start with "Dev mode: on".
		bool any_local_mod = false;
		for (const auto& module : m_modules)
		{
			any_local_mod = h2_local_mods::is_local_mod(module->info());
			if (any_local_mod)
			{
				break;
			}
		}
		if (h2_dev_mode::enabled() || any_local_mod)
		{
			text += "Dev mode: on\n";
		}
		for (const auto& module : m_modules)
		{
			// Hell2Pomegranate: dev mode overlay (#111). The pure helper adds the " [local]" tag before the error
			// count. No project paths: a crash report can be shared with other people.
			text += h2_local_mods::crash_mod_line(
			                                      module->guid(),
			                                      module->manifest().version_number,
			                                      module->m_error_count,
			                                      h2_local_mods::is_local_mod(module->info()));
			text += "\n";
		}
		if (m_modules.empty())
		{
			// Hell2Pomegranate: (#111) the check reads m_modules now, because the dev mode line above can make the
			// text non-empty while no mod is loaded.
			text += "(no mods are loaded)\n";
		}
		h2_crash_set_mod_list(text.c_str());
	}

	void lua_manager::unload_module(const std::string& module_guid)
	{
		std::scoped_lock guard(m_module_lock);

		std::erase_if(m_modules,
		              [&](auto& module)
		              {
			              return module_guid == module->guid();
		              });
	}

	bool lua_manager::module_exists(const std::string& module_guid)
	{
		std::scoped_lock guard(m_module_lock);

		for (const auto& module : m_modules)
		{
			if (module->guid() == module_guid)
			{
				return true;
			}
		}

		return false;
	}

	lua_module* lua_manager::get_fallback_module()
	{
		return m_modules[0].get();
	}

	void lua_manager::unload_all_modules()
	{
		std::scoped_lock guard(m_module_lock);

		m_modules.clear();
	}
} // namespace big
