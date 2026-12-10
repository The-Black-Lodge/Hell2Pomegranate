// Hell2Pomegranate: borrowed in part from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE): the lovely
// injector integration (main.cpp:1193-1236, 2927-2928, 3485-3486). Divergences are marked "Hell2Pomegranate:".
#include "hades2/hades_lua.hpp"

#include "hell2pomegranate/dev_mode.hpp"   // Hell2Pomegranate: dev mode (#107)
#include "hell2pomegranate/local_mods.hpp" // Hell2Pomegranate: the local mod scan (#107)
#include "hell2pomegranate/lovely_rebuild.hpp" // Hell2Pomegranate: the lovely rebuild flag (#108 "Hot reload")

#include <file_manager/file_manager.hpp>
#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

using namespace big; // Hell2Pomegranate: main.cpp is inside "using namespace big" upstream

// Hell2Pomegranate (#108): UTF-8 string of a path, the same way the scan seam does it.
static std::string path_to_utf8(const std::filesystem::path &path)
{
	const auto u8 = path.u8string();
	return std::string(reinterpret_cast<const char *>(u8.data()), u8.size());
}

static const char *canonicalize_lovely_chunk_name(const char *name)
{
	if (name == nullptr)
	{
		return name;
	}

	// Hades2ModExtension replaces game chunk names with source-style paths, so we need to change them back to what lovely patches expect
	constexpr std::string_view hades2_mod_extension_prefix = "@Content/Scripts/";
	const std::string_view chunk_name{name};
	if (chunk_name.starts_with(hades2_mod_extension_prefix))
	{
		return name + hades2_mod_extension_prefix.size();
	}

	return name;
}

static int hook_game_luaL_loadbufferx(lua_State *L, const char *original_file_content_ptr, size_t original_file_content_size, const char *name, char *mode)
{
	h2_crash_note_lua("Lua file, loading", name); // Hell2Pomegranate: crash reports (#81)
	const auto *apply_buffer_result = lovely_apply_buffer_patches(
	    original_file_content_ptr,
	    original_file_content_size,
	    canonicalize_lovely_chunk_name(name),
	    (const char *)big::g_file_manager.get_project_folder("plugins").get_path().u8string().c_str());

	assert(apply_buffer_result);

	if (apply_buffer_result->status != lovely_ApplyBufferPatchesResultEnum::Ok)
	{
		LOG(DEBUG) << "lovely_apply_buffer_patches returned " << static_cast<int>(apply_buffer_result->status);
	}

	const auto res =
	    big::g_hooking->get_original<hook_game_luaL_loadbufferx>()(L, apply_buffer_result->data_ptr, apply_buffer_result->data_len, name, mode);

	if (apply_buffer_result->status == lovely_ApplyBufferPatchesResultEnum::Ok)
	{
		free(apply_buffer_result->data_ptr);
	}

	free((void *)apply_buffer_result);

	return res;
}

static void init_lovely_table();

// Hell2Pomegranate: the game thread calls this from process_file_watcher_queue (lua_manager.cpp). It rebuilds the
// lovely patch table only once per request from the local mod watcher thread (hell2pomegranate/lovely_rebuild.hpp).
// The watcher thread must never touch the patch table: PATCH_TABLE is static mut inside lovely-lib.
void h2_lovely_rebuild::rebuild_if_requested()
{
	if (h2_lovely_rebuild::take())
	{
		init_lovely_table();
	}
}

// Hell2Pomegranate: upstream queues the hook among its Lua hooks (main.cpp:2927-2928) and calls lovely_init later in its
// startup (main.cpp:3485-3486); here both happen in one call from the boot (src/core/rom_glue.cpp), before the hooks
// are enabled and so before the game loads any script.
void h2_init_lovely()
{
	// The empty upstream name cannot be reported if this required hook fails.
	big::hooking::detour_hook_helper::add_queue<hook_game_luaL_loadbufferx>("luaL_loadbufferx", big::hades2_symbol_to_address["luaL_loadbufferx"]);

	init_lovely_table();
}

// Hell2Pomegranate (#108 "Hot reload"): builds the patch table from the installed plugins folder and the local mod
// scan. h2_init_lovely calls it once at boot; h2_lovely_rebuild::rebuild_if_requested calls it again on the game
// thread when the watcher flag is set (hell2pomegranate/lovely_rebuild.hpp). Calling it again is safe: the
// lovely-lib patch replaces the table on each init.
static void init_lovely_table()
{
	const auto plugins_path = g_file_manager.get_project_folder("plugins").get_path();

	// Hell2Pomegranate (#108 safety rule): the main folder passed to lovely-lib must be a folder inside the mod root,
	// because lovely-lib deletes <parent of the main folder>/lovely_dump. When the parent of the main folder is not
	// the mod root, log an error and skip the init.
	if (plugins_path.empty() || plugins_path.parent_path() != g_file_manager.get_base_dir())
	{
		LOG(ERROR) << "Dev mode check: the plugins folder " << path_to_utf8(plugins_path)
		           << " is not inside the mod root " << path_to_utf8(g_file_manager.get_base_dir())
		           << "; not calling the lovely init.";
		return;
	}

	// Hell2Pomegranate: lovely patches from local mods (#108). h2_init_lovely always calls the new function; it
	// passes empty lists when DevMode is off. The main folder stays the installed plugins folder: lovely-lib reads
	// project files only, and it deletes <parent>/lovely_dump, so a project path must never be the main folder.
	std::vector<std::string> local_dirs;
	std::vector<std::string> skip_names;

	if (h2_dev_mode::enabled())
	{
		const auto local_mods = h2_local_mods::scan_local_mods(h2_dev_mode::from_paths(), h2_dev_mode::exclude_paths());

		// The skip rule (#108): when a local mod replaces an installed mod, lovely-lib ignores all of the installed
		// mod, including plugins/<guid>/lovely. An installed mod is a folder under the plugins folder that holds a
		// main.lua, the same discovery the loader uses. The local mod IDs use the same namespace-name shape, matched
		// ASCII case-insensitively, like the skip names inside lovely-lib.
		std::set<std::string> replaced_guids;
		for (const auto &mod : local_mods)
		{
			replaced_guids.insert(mod.guid);
		}
		if (!replaced_guids.empty() && std::filesystem::is_directory(plugins_path))
		{
			for (const auto &entry : std::filesystem::directory_iterator(plugins_path, std::filesystem::directory_options::skip_permission_denied))
			{
				if (!entry.is_directory())
				{
					continue;
				}
				const std::string name = path_to_utf8(entry.path().filename());
				// Only skip when a local mod replaces this installed mod; a plain main.lua folder is kept.
				if (replaced_guids.contains(h2_local_mods::lowercase_ascii(name)))
				{
					skip_names.push_back(name);
				}
			}
		}

		for (const auto &mod : local_mods)
		{
			for (const auto &dir : mod.lovely_dirs)
			{
				// The safety rule (#108): the parent of a local folder must be a real folder inside a project
				// folder, and lovely-lib must never treat a project path as its main folder. The check per the
				// decision: the parent of the folder lovely-lib loads from must exist; log an error and skip the
				// entry when it does not.
				std::error_code ec;
				if (!std::filesystem::is_directory(dir.parent_path(), ec) || ec)
				{
					LOG(ERROR) << "Dev mode: skipping the lovely patch folder " << path_to_utf8(dir)
					           << " of the local mod " << mod.guid << ": its parent folder cannot be read.";
					continue;
				}
				local_dirs.push_back(path_to_utf8(dir));
			}
		}
	}

	// The arrays are argv-like C string arrays. Keep them alive for the whole call.
	std::vector<const char *> local_ptrs;
	local_ptrs.reserve(local_dirs.size());
	for (auto &s : local_dirs)
	{
		local_ptrs.push_back(s.c_str());
	}
	std::vector<const char *> skip_ptrs;
	skip_ptrs.reserve(skip_names.size());
	for (auto &s : skip_names)
	{
		skip_ptrs.push_back(s.c_str());
	}

	const auto res = lovely_init_with_local_mods((const char *)plugins_path.u8string().c_str(),
	                                             local_ptrs.empty() ? nullptr : local_ptrs.data(),
	                                             local_ptrs.size(),
	                                             skip_ptrs.empty() ? nullptr : skip_ptrs.data(),
	                                             skip_ptrs.size());
	LOG(INFO) << "lovely_init returned " << (int32_t)res << " (" << local_dirs.size() << " local mod lovely folders, "
	          << skip_names.size() << " replaced installed mods skipped)";
}
