// Hell2Pomegranate: borrowed in part from Hell2Modding src/lua_extensions/bindings/hades/data.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Divergences are marked "Hell2Pomegranate:".
//
// Hell2Pomegranate: ported so far: on_sjson_read_as_string with the game file-stream hooks that fire it,
// SJSON_DATA_DIR_NAME, get_string_from_hash_guid / get_hash_guid_from_string, load_package_overrides_get / _set (with
// the LoadPackage hook), add_granny_file (#24) and register_sjson_file / register_content_directory /
// register_file_redirect / register_plugin_file (#15), add_package_file (#30). On Mac, Windows' CreateStream / CreateStreamWithRetry / PlatformOpenFile hooks become one
// hook on FileStreamOpen, The Forge's PlatformOpenFile with an extra leading IFileSystem* (research:
// mac-symbol-map.md, file redirection). reload_game_data, draw_swap_to_variant and draw_restore_stock raise "not yet supported on macOS" (see bind).
#include "data.hpp"
#include "fatal.h" // Hell2Pomegranate

#include "sjson_overlay.hpp"

#include <hell2pomegranate/mod_path.hpp>
#include "crash_report.h" // Hell2Pomegranate: crash reports (#81)

#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>
#include <lua/lua_manager.hpp>
#include <string/string.hpp>
#include <lua_extensions/lua_manager_extension.hpp>
#include <lua_extensions/lua_module_ext.hpp>
#include <mutex>
#include <ankerl/unordered_dense.h>
#include <sstream>
#include <format>
#include <fstream>
#include <vector>
#include "hell2pomegranate/package_guid.hpp" // Hell2Pomegranate: owner GUID checks for LoadPackages (#99)

// Defined in hades2/plugin_files.cpp (upstream main.cpp): file redirect maps for custom assets
extern std::unordered_map<std::string, std::string> additional_granny_files;
extern std::unordered_map<std::string, std::string> additional_map_files;

#include "hades2/plugin_file_registry.hpp"

extern int ends_with(const char* str, const char* suffix);

namespace sgg
{
	// Hell2Pomegranate: from Hell2Modding hades_ida.hpp (not borrowed whole).
	struct HashGuid
	{
		unsigned int mId;
	};

	enum PackageGroup : int32_t
	{
	};
} // namespace sgg

namespace lua::hades::data
{
	static std::recursive_mutex g_load_packages_overrides_mutex;

	using HashGuidIdType = decltype(sgg::HashGuid::mId);

	static ankerl::unordered_dense::map<HashGuidIdType, std::vector<HashGuidIdType>> g_load_packages_overrides;

	// Lua API: Function
	// Table: data
	// Name: get_string_from_hash_guid
	// Param: hash_guid: integer: Hash value.
	// Returns: string: Returns the string corresponding to the provided hash value.
	static const char* get_string_from_hash_guid(lua_Number hash_guid)
	{
		static auto gStringBuffer = big::hades2_symbol_to_address["sgg::HashGuid::gStringBuffer"].as<const char**>();
		if (!gStringBuffer || !*gStringBuffer)
		{
			return "";
		}

		return &(*gStringBuffer)[(HashGuidIdType)hash_guid];
	}

	// Lua API: Function
	// Table: data
	// Name: get_hash_guid_from_string
	// Param: str: string: String value.
	// Returns: number: Returns the hash guid corresponding to the provided string value.
	HashGuidIdType get_hash_guid_from_string(std::string str)
	{
		// Hell2Pomegranate: Mac HashGuid::Lookup is `static HashGuid Lookup(const char*, size_t)` with the result in w0; upstream
		// calls the MSVC hidden-return-pointer form Lookup(&res, str, len) (#4, mac-symbol-map.md section 4).
		static auto Lookup = big::hades2_symbol_to_address["sgg::HashGuid::Lookup"].as_func<uint32_t(const char*, size_t)>();
		if (!Lookup)
		{
			return 0;
		}
		sgg::HashGuid res{};
		res.mId = Lookup(str.c_str(), str.size());

		return res.mId;
	}

	static void hook_LoadPackage(void* this_, sgg::HashGuid packageName, sgg::PackageGroup group)
	{
		std::scoped_lock l(g_load_packages_overrides_mutex);

		// Example logs:
		// NikkelM-ColouredBiomeMap
		// MainMenu
		// Launch
		// GUI
		//LOG(ERROR) << get_string_from_hash_guid(packageName.mId);

		auto it = g_load_packages_overrides.find(packageName.mId);
		if (it != g_load_packages_overrides.end())
		{
			for (const auto p : it->second)
			{
				big::g_hooking->get_original<hook_LoadPackage>()(this_, sgg::HashGuid{.mId = p}, group);
			}
		}
		else
		{
			big::g_hooking->get_original<hook_LoadPackage>()(this_, packageName, group);
		}
	}

	// Lua API: Function
	// Table: data
	// Name: load_package_overrides_get
	// Param: hash_guid: number: The HashGuid to look up.
	// Returns: table<number>: A table of HashGuid values that replace the input.
	// Returns the override list for the given HashGuid. If LoadPackage(hash_guid)
	// is called, each HashGuid in this list will be loaded instead.
	static sol::table load_package_overrides_get(lua_Number hash_guid)
	{
		std::scoped_lock l(g_load_packages_overrides_mutex);

		auto res = sol::table(big::g_lua_manager->lua_state(), sol::create);

		for (const auto id : g_load_packages_overrides[(HashGuidIdType)hash_guid])
		{
			res.add((lua_Number)id);
		}

		return res;
	}

	// Lua API: Function
	// Table: data
	// Name: load_package_overrides_set
	// Param: hash_guid: number: The original HashGuid that will be replaced.
	// Param: hash_guid_table_override: table<number>: List of HashGuid values that should be used instead.
	// Defines an override list for a given HashGuid. When LoadPackage(hash_guid)
	// is called, it will instead load each HashGuid listed in the override table.
	static void load_package_overrides_set(lua_Number hash_guid, sol::table overrides)
	{
		std::scoped_lock l(g_load_packages_overrides_mutex);

		std::stringstream ss;

		ss << "Overrides for " << (HashGuidIdType)hash_guid << "(" << get_string_from_hash_guid(hash_guid) << ")"
		   << ": ";

		bool first = true;

		for (const auto& [k, v] : overrides)
		{
			if (v.is<lua_Number>())
			{
				const auto id = (HashGuidIdType)v.as<lua_Number>();
				g_load_packages_overrides[hash_guid].push_back(id);

				if (!first)
				{
					ss << ", ";
				}
				first = false;

				ss << id;
			}
		}

		LOG(INFO) << ss.str();
	}

	// Lua API: Function
	// Table: data
	// Name: add_granny_file
	// Param: filename: string: The GPK filename (e.g. "Melinoe.gpk").
	// Param: full_path: string: The full filesystem path to the GPK file.
	// Registers a custom GPK file for file-redirection at runtime, allowing
	// hot-loading of GPK assets that were not present during initial scan.
	static void add_granny_file(const std::string& filename, const std::string& full_path)
	{
		// Explicitly not checking for duplicates/overrides as the only way mods currently work are by
		// replacing vanilla .gpk files.
		// Hell2Pomegranate: under the plugin-files lock (the fsAppendPathComponent redirect reads this map on loader threads)
		std::unique_lock l(g_plugin_files_mutex);
		additional_granny_files[filename] = full_path;
		LOG(INFO) << "Adding to granny files (runtime): " << full_path;
	}

	// Lua API: Function
	// Table: data
	// Name: add_package_file
	// Param: filename: string: The PKG or PKG_MANIFEST filename.
	// Param: full_path: string: The full filesystem path to the file.
	// Registers a custom PKG/PKG_MANIFEST file for file-redirection at runtime.
	// To register both a 720p and 1080p version of the same package, create a `720p` and `1080p` parent directory
	// and place the corresponding `.pkg` and `.pkg_manifest` files inside each.
	// If the parent folder is not named `1080p` or `720p`, the file is treated as the 1080p version by default.
	static void add_package_file(const std::string& filename, const std::string& full_path_in)
	{
		const std::string full_path = h2_mod_path(full_path_in); // Hell2Pomegranate: Mod paths may use '\\' (ADR 0005)
		if (std::filesystem::path vanilla_path;
		    sjson_overlay::replaces_vanilla_file((char*)(std::filesystem::path(full_path).parent_path() / filename).u8string().c_str(), vanilla_path))
		{
			LOG(ERROR) << "File '" << full_path << "' has the same name as the vanilla file '"
			           << (char*)vanilla_path.u8string().c_str()
			           << "' and would replace it when loaded. Skipping it to keep the vanilla content intact. "
			           << "Give the file a unique name, ideally including your AuthorName-ModName.";
			return;
		}

		const std::string parent_dir = (char*)std::filesystem::path(full_path).parent_path().filename().u8string().c_str();

		// Hell2Pomegranate: under the plugin-files lock (the fsAppendPathComponent redirect reads this map on loader threads)
		std::unique_lock l(g_plugin_files_mutex);
		additional_package_files[filename].add(parent_dir, full_path);
		LOG(INFO) << "Adding to package files (runtime): " << full_path;
	}

	static std::unordered_map<void*, std::filesystem::path> g_sjson_FileStream_to_filepath;
	static constexpr size_t g_sjson_size_multiplier_for_patches = 8;

	static size_t hook_FileStreamGetFileSize(uintptr_t pFile)
	{
		std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);

		// that offset can be asserted inside PlatformOpenFile at the bottom
		auto size = *(size_t*)(pFile + 0x20);

		// The returned size is used after for allocating the output buffer and the Read call.
		auto it = g_sjson_FileStream_to_filepath.find((void*)pFile);
		if (it != g_sjson_FileStream_to_filepath.end())
		{
			size *= g_sjson_size_multiplier_for_patches;
		}

		return size;
	}

	// Hell2Pomegranate: thread_local instead of a global guarded by the manager mutex: the texture streamer thread also calls
	// fsAppendPathComponent (research: mac-symbol-map.md), so the stream being opened is per thread.
	static thread_local void* g_current_file_stream = nullptr;

	static constexpr size_t g_GetFileSize_index = 7; // gSystemFileIO slot 7 on Mac too (mac-symbol-map.md)

	// Hell2Pomegranate: stands in for upstream's hook_sgg_PlatformFile_CreateStream(WithRetry) (which set g_current_file_stream
	// around the open) and hook_PlatformOpenFile (which patched GetFileSize after a successful open). On Mac both
	// CreateStream variants are inlined and every open goes through FileStreamOpen(IFileSystem*, ResourceDirectory,
	// const char*, FileMode, FileStream*).
	static bool hook_FileStreamOpen(void* io, int32_t resourceDir, const char* fileName, int32_t mode, void* file_stream)
	{
		// Hell2Pomegranate: forget any SJSON path recorded for an earlier stream at this address. Upstream never erases entries,
		// so a reused FileStream address would inherit a stale .sjson path (size x8, callbacks on the wrong file).
		{
			std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);
			g_sjson_FileStream_to_filepath.erase(file_stream);
		}

		g_current_file_stream = file_stream;

		const auto res = big::g_hooking->get_original<hook_FileStreamOpen>()(io, resourceDir, fileName, mode, file_stream);

		g_current_file_stream = nullptr;

		if (res)
		{
			// We need to hook IFileSystem::GetFileSize too because the buffer is preallocated through malloc before the Read call happens.
			// This is dirty as hell but we'll just multiply the size with g_sjson_size_multiplier_for_patches as I don't think
			// it's possible to know in advance what our patches to the game files will do to the file size.
			{
				// struct IFileSystem, gSystemFileIO on Mac
				void** FileStream_vtable               = *(void***)file_stream;
				FileStream_vtable[g_GetFileSize_index] = (void*)hook_FileStreamGetFileSize;
			}
		}

		return res;
	}

	static void hook_fsAppendPathComponent(const char* basePath, const char* pathComponent, char* output /*size: 512*/)
	{
		big::g_hooking->get_original<hook_fsAppendPathComponent>()(basePath, pathComponent, output);

		if (output && g_current_file_stream)
		{
			std::filesystem::path output_ = output;
			if (output_.extension() == ".sjson")
			{
				std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);

				// If the output was redirected to an SJSON overlay path, it won't match sjson.hook filters
				// sjson.hook filters use Content/ paths, which we need to reconstruct
				// The base path is the ResourceDirectory root (e.g. "C:\...\Content\Game\Animations"), and pathComponent is the filename
				// We check if the output contains the overlay marker and fall back to the original path
				std::string output_str = (char*)output_.u8string().c_str();
				if (output_str.find(sjson_overlay::SJSON_DATA_DIR_NAME) != std::string::npos)
				{
					// Output was redirected to overlay - build the original Content/ path instead
					// Hell2Pomegranate: a string, because upstream's fixed buffer cuts long paths short.
					std::string original_path = basePath;
					if (!original_path.empty() && original_path.back() != '\\' && original_path.back() != '/')
					{
						original_path += '\\';
					}
					original_path += pathComponent;
					g_sjson_FileStream_to_filepath[g_current_file_stream] = original_path;
				}
				else
				{
					g_sjson_FileStream_to_filepath[g_current_file_stream] = output_;
				}
			}
		}
	}

	static bool check_path(const std::filesystem::path& firstPath, const std::filesystem::path& secondPath)
	{
		std::string full_file_path = (char*)firstPath.u8string().c_str();
		std::string user_path      = (char*)secondPath.u8string().c_str();

		full_file_path = big::string::replace(full_file_path, "\\", "/");
		user_path      = big::string::replace(user_path, "\\", "/");

		return full_file_path.contains(user_path);
	}

	static size_t hook_FileStreamRead(void* file_stream, void* outputBuffer, size_t bufferSizeInBytes)
	{
		std::unique_lock l(big::lua_manager_extension::g_manager_mutex, std::defer_lock);

		std::filesystem::path file_path;

		bool is_game_data = false;
		if (bufferSizeInBytes > 4)
		{
			l.lock();

			const auto it = g_sjson_FileStream_to_filepath.find(file_stream);
			if (it != g_sjson_FileStream_to_filepath.end())
			{
				file_path = it->second;
				// The actual size of the buffer in this case is half.
				bufferSizeInBytes /= g_sjson_size_multiplier_for_patches;
				is_game_data       = true;
			}
			else
			{
				l.unlock();
			}
		}

		auto size_read = big::g_hooking->get_original<hook_FileStreamRead>()(file_stream, outputBuffer, bufferSizeInBytes);

		if (is_game_data)
		{
			bool any_modif_happened = false;
			std::string new_string;
			bool assigned_new_string = false;

			for (const auto& mod_ : big::g_lua_manager->m_modules)
			{
				auto mod = (big::lua_module_ext*)mod_.get();
				const auto callbacks = mod->m_data_ext.m_on_sjson_game_data_read;
				for (const auto& info : callbacks)
				{
					if (info.m_file_path.empty() || (info.m_file_path.size() && check_path(file_path, info.m_file_path)))
					{
						if (info.m_is_string_read)
						{
							if (!assigned_new_string)
							{
								new_string.assign((const char*)outputBuffer, bufferSizeInBytes);
								assigned_new_string = true;
							}

							const auto res = info.m_callback((char*)file_path.u8string().c_str(), new_string.data());
							if (res.valid() && res.get_type() == sol::type::string)
							{
								new_string = res.get<std::string>();

								//LOG(INFO) << (char*)file_path.u8string().c_str() << " | " << new_string.size() << " | orig: " << bufferSizeInBytes << " | " << new_string;

								LOG(DEBUG) << "Applying SJSON on read callback for file: " << (char*)file_path.u8string().c_str() << " from mod: " << mod->guid();

								if (bufferSizeInBytes * g_sjson_size_multiplier_for_patches < new_string.size())
								{
									std::stringstream ss;
									ss << "SJSON mod patches won't work correctly because of my bad coding, please "
									      "make an "
									      "issue on the Hell2Modding repo, make sure to pass this info: Original file "
									      "size "
									   << bufferSizeInBytes << " | New size: " << bufferSizeInBytes * g_sjson_size_multiplier_for_patches
									   << " | Needed size for patch: " << new_string.size()
									   << " | filename: " << (char*)file_path.u8string().c_str();
									const auto message = ss.str();
									LOG(ERROR) << message;
									Logger::FlushQueue();
									// Hell2Pomegranate: no MessageBoxA/TerminateProcess. A crash report is written (#81),
									// then an alert is shown before the stop.
									h2_crash_report_event("Stop", message.c_str(), nullptr);
									h2_fatal_stop(message.c_str());
								}

								any_modif_happened = true;
							}
						}
					}
				}
			}

			if (any_modif_happened)
			{
				memcpy(outputBuffer, new_string.data(), new_string.size());
				size_read = new_string.size();
			}
		}

		return size_read;
	}

	// Lua API: Function
	// Table: data
	// Name: on_sjson_read_as_string
	// Param: function: function: Function called when game data file is read. The function must match signature: (string (file_path_being_read), string (file_content_buffer)) -> returns nothing (nil) or the new file buffer (string)
	// Param: file_path_being_read: string: optional. Use only if you want your lua function to be called for a given file_path.
	static void on_sjson_read_as_string_no_path_filter(sol::protected_function func, sol::this_environment env)
	{
		std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);

		auto mod = (big::lua_module_ext*)big::lua_module::this_from(env);
		if (mod)
		{
			mod->m_data_ext.m_on_sjson_game_data_read.emplace_back("", true, func);
		}
	}

	static void on_sjson_read_as_string_with_path_filter(sol::protected_function func, const std::string& file_path_being_read, sol::this_environment env)
	{
		std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);

		auto mod = (big::lua_module_ext*)big::lua_module::this_from(env);
		if (mod)
		{
			mod->m_data_ext.m_on_sjson_game_data_read.emplace_back(file_path_being_read, true, func);
		}
	}

	// Hell2Pomegranate: Hell2Modding shows a MessageBox and calls TerminateProcess (data.cpp). Here a crash report is
	// written (#81), then an alert is shown before the stop.
	[[noreturn]] static void fail_package(const std::string& message)
	{
		LOG(ERROR) << message;
		Logger::FlushQueue();
		h2_crash_report_event("Stop", message.c_str(), nullptr);
		h2_fatal_stop(message.c_str());
	}

	void bind(sol::state_view& state, sol::table& lua_ext)
	{
		// Hell2Pomegranate: the file-stream hooks behind on_sjson_read_as_string (upstream data.cpp:497-522, Mac symbols).
		{
			static auto hook_open = big::hooking::detour_hook_helper::add<hook_FileStreamOpen>("hook_FileStreamOpen", big::hades2_symbol_to_address["FileStreamOpen"]);
			static auto hook_read = big::hooking::detour_hook_helper::add<hook_FileStreamRead>("hook_FileStreamRead", big::hades2_symbol_to_address["FileStreamRead"]);
			static auto hook_append = big::hooking::detour_hook_helper::add<hook_fsAppendPathComponent>("hook_fsAppendPathComponent", big::hades2_symbol_to_address["fsAppendPathComponent"]);
		}

		{
			static auto hook_ = big::hooking::detour_hook_helper::add<hook_LoadPackage>("hook_LoadPackage", big::hades2_symbol_to_address["sgg::GameAssetManager::LoadPackage"]);
		}

		auto ns = lua_ext.create_named("data");
		ns.set_function("on_sjson_read_as_string", sol::overload(on_sjson_read_as_string_no_path_filter, on_sjson_read_as_string_with_path_filter));

		ns.set_function("get_string_from_hash_guid", get_string_from_hash_guid);
		ns.set_function("get_hash_guid_from_string", get_hash_guid_from_string);

		ns.set_function("load_package_overrides_get", load_package_overrides_get);
		ns.set_function("load_package_overrides_set", load_package_overrides_set);
		ns.set_function("add_granny_file", add_granny_file);

		ns["SJSON_DATA_DIR_NAME"] = sjson_overlay::SJSON_DATA_DIR_NAME;

		// Lua API: Function
		// Table: data
		// Name: register_sjson_file
		// Param: absolute_path: string: The absolute filesystem path to a .sjson file inside a <SJSON_DATA_DIR_NAME> directory.
		// Returns: boolean: true if registered successfully, false if the file is a duplicate, would replace a vanilla file, is not a .sjson, or the path does not contain <SJSON_DATA_DIR_NAME>.
		// Registers a .sjson file so the engine discovers and loads it as if it were in the game's `Content/Game/` directory.
		ns.set_function("register_sjson_file", [](const std::string& absolute_path) -> bool {
			std::string normalized = sjson_overlay::normalize_path(absolute_path);
			const std::string marker = std::string(sjson_overlay::SJSON_DATA_DIR_NAME) + "/";
			auto pos = normalized.find(marker);
			if (pos == std::string::npos)
			{
				LOG(WARNING) << "[SJSON] register_sjson_file: aborting, path does not contain '" << sjson_overlay::SJSON_DATA_DIR_NAME << "/' directory: " << absolute_path;
				return false;
			}
			// Convention: <SJSON_DATA_DIR_NAME> implicitly maps to Game/ in Content
			std::string logical_relpath = "Game/" + normalized.substr(pos + marker.size());
			// Hell2Pomegranate: the file system path is the normalised one (a Mod path may use '\\').
			return sjson_overlay::register_content_file(logical_relpath, normalized);
		});

		// Lua API: Function
		// Table: data
		// Name: register_content_directory
		// Param: absolute_base_path: string: Absolute path to a directory whose structure mirrors `Content/Game/` (e.g. containing `Animations/`, `Text/en/`, etc.)
		// Scans the directory recursively and registers all .sjson files found. Each file's engine path is derived from its position in the directory tree.
		ns.set_function("register_content_directory", [](const std::string& absolute_base_path) {
			sjson_overlay::scan_content_directory(std::filesystem::path(sjson_overlay::normalize_path(absolute_base_path))); // Hell2Pomegranate: Mod path
		});

		// Lua API: Function
		// Table: data
		// Name: register_file_redirect
		// Param: content_relative_path: string: The path relative to Content/, e.g. "Maps/D_Hub.map_text" or "Maps/bin/D_Hub.thing_bin"
		// Param: absolute_path: string: The absolute filesystem path to the actual file
		// Returns: boolean: true if registered, false if duplicate
		// Registers a file redirect so the engine loads it from an external location instead of Content/.
		ns.set_function("register_file_redirect", [](const std::string& content_relative_path, const std::string& absolute_path_in) -> bool {
			const std::string absolute_path = sjson_overlay::normalize_path(absolute_path_in); // Hell2Pomegranate: Mod path
			std::string normalized = sjson_overlay::normalize_path(content_relative_path);

			if (std::filesystem::path vanilla_path; sjson_overlay::vanilla_file_exists(normalized, vanilla_path))
			{
				LOG(ERROR) << "Redirecting the vanilla file '" << (char*)vanilla_path.u8string().c_str() << "' to '"
				           << absolute_path
				           << "' would replace it when loaded. Skipping it to keep the vanilla content "
				           << "intact. Use a unique path that does not exist yet, ideally including your AuthorName-ModName.";
				return false;
			}

			std::unique_lock lock(sjson_overlay::g_overlay_mutex);
			if (sjson_overlay::g_path_index.count(normalized))
			{
				return false;
			}
			sjson_overlay::g_path_index[normalized] = absolute_path;
			LOG(INFO) << "Adding file redirect: " << normalized << " -> " << absolute_path;
			return true;
		});

		// Lua API: Function
		// Table: data
		// Name: register_plugin_file
		// Param: filename: string: The filename (e.g. "D_Boss01.map_text", "HadesBattleIdle.bik", "Zagreus.fsb")
		// Param: absolute_path: string: The absolute filesystem path to the file
		// Returns: boolean: true if registered, false if already registered or unsupported extension
		// Registers a file for engine injection and redirect. Routes to the appropriate internal registry.
		// Supported extensions: .map_text, .thing_bin, .bik, .bik_atlas, .fsb, .txt.
		ns.set_function("register_plugin_file", [](const std::string& filename, const std::string& absolute_path_in) -> bool {
			const std::string absolute_path = sjson_overlay::normalize_path(absolute_path_in); // Hell2Pomegranate: Mod path
			std::unordered_map<std::string, std::string>* target = nullptr;
			const char* label = nullptr;
			bool is_bik = false;

			if (ends_with(filename.c_str(), ".map_text") || ends_with(filename.c_str(), ".thing_bin"))
			{
				target = &additional_map_files;
				label = "map";
			}
			else if (ends_with(filename.c_str(), ".bik") || ends_with(filename.c_str(), ".bik_atlas"))
			{
				is_bik = true;
				label = "bik";
			}
			else if (ends_with(filename.c_str(), ".fsb"))
			{
				target = &additional_vo_files.fsb_files;
				label = "VO (fsb)";
			}
			else if (ends_with(filename.c_str(), ".txt"))
			{
				target = &additional_vo_files.txt_files;
				label = "VO (txt)";
			}

			if (!target && !is_bik)
			{
				LOG(WARNING) << "register_plugin_file: unsupported extension for '" << filename << "'";
				return false;
			}

			const std::string located_as =
			    (char*)(std::filesystem::path(absolute_path).parent_path() / filename).u8string().c_str();

			if (std::filesystem::path vanilla_path; sjson_overlay::replaces_vanilla_file(located_as, vanilla_path))
			{
				LOG(ERROR) << "File '" << absolute_path << "' has the same name as the vanilla file '"
				           << (char*)vanilla_path.u8string().c_str()
				           << "' and would replace it when loaded. Skipping it to keep the vanilla content intact. "
				           << "Give the file a unique name, ideally including your AuthorName-ModName.";
				return false;
			}

			std::unique_lock lock(g_plugin_files_mutex);

			if (is_bik)
			{
				auto& bik = additional_bik_files[filename];
				if (strstr(absolute_path.c_str(), "720p"))
				{
					bik.path_720p = absolute_path;
				}
				else
				{
					bik.path_1080p = absolute_path;
				}
			}
			else
			{
				if (target->count(filename))
				{
					return false;
				}
				(*target)[filename] = absolute_path;
			}

			LOG(INFO) << "Adding to " << label << " files: " << absolute_path;
			return true;
		});

		ns.set_function("add_package_file", add_package_file);

		// Hell2Pomegranate: the owner GUID checks of Hell2Modding's game.LoadPackages override (data.cpp, #99). A bad
		// package stops the game with a message, as Hell2Modding does. A package with no .pkg_manifest is not checked (#60).
		state["sol.__h2m_LoadPackages__"] = state["LoadPackages"];
		state["LoadPackages"]             = [](sol::table args, sol::this_state state_)
		{
			std::scoped_lock l(big::lua_manager_extension::g_manager_mutex);

			for (const auto& [k, v] : args)
			{
				if (!k.is<std::string>() || !v.is<std::string>())
				{
					continue;
				}
				const auto key   = k.as<std::string>();
				const auto value = v.as<std::string>();
				if (key != "Name" || !value.contains("plugins_data"))
				{
					continue;
				}

				const std::filesystem::path package_path = value;
				const std::string stem                   = (char*)package_path.stem().u8string().c_str();

				std::vector<std::string> mod_guids;
				if (big::g_lua_manager)
				{
					for (const auto& mod_ : big::g_lua_manager->m_modules)
					{
						mod_guids.push_back(mod_->guid());
					}
				}

				if (!h2_package_guid::package_name_has_owner(package_path, mod_guids))
				{
					const auto message = std::format(
					    "Hell2Pomegranate requires the .pkg file in the plugins_data folder to contain "
					    "the owner mod guid in its filename.\nIt is used to guarantee the "
					    "uniqueness of the name and for internal purposes.\nPackage File Path: {}",
					    value);
					fail_package(message);
				}

				// No .pkg_manifest file means no manifest check (#60).
				const std::string manifest_path = value + ".pkg_manifest";
				std::ifstream file(manifest_path, std::ios::binary | std::ios::ate);
				if (file.is_open())
				{
					const auto size = file.tellg();
					file.seekg(0, std::ios::beg);
					std::string bytes(static_cast<size_t>(size), '\0');
					file.read(bytes.data(), size);

					if (!h2_package_guid::manifest_has_owner(bytes, stem))
					{
						const auto message = std::format(
						    "Hell2Pomegranate requires the .pkg_manifest file in the plugins_data folder to "
						    "contain the owner mod guid in its assets paths.\nPackage File Path: {}\nowner mod guid "
						    "needed: {}",
						    manifest_path, stem);
						fail_package(message);
					}
				}
			}

			return sol::state_view(state_)["sol.__h2m_LoadPackages__"](args);
		};

		// Hell2Pomegranate: still unsupported (#30):
		// - reload_game_data: on Mac, ReadGameData has the model and animation loading inlined into it
		//   (Granny3D::AddModelData, OptimizedBufferToGrannyFile, AnimationData::Read), and upstream only makes a reload
		//   safe by hooking LoadAllModelAndAnimationData / ReadAllAnimationData to run once, which don't exist here.
		// - draw_swap_to_variant / draw_restore_stock: they swap the entry DoDraw3D draws; DoDraw3D is inlined into
		//   RenderCommands::Run on Mac, with no call to redirect (see draw.cpp).
		// No mod in the sampled set uses any of them.
		for (const char* fn : {"reload_game_data", "draw_swap_to_variant", "draw_restore_stock"})
		{
			const std::string full = std::format("rom.data.{}", fn);
			ns.set_function(fn,
			                [full](sol::this_state L, sol::variadic_args) -> int
			                {
				                return luaL_error(L, "%s is not yet supported on macOS", full.c_str());
			                });
		}
	}
} // namespace lua::hades::data
