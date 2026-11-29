// h2macos: borrowed in part from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE).
// Divergences are marked "h2macos:".
//
// h2macos: ported so far: the package (.pkg / .pkg_manifest), granny (.gpk) and SJSON-overlay parts of upstream's
// plugin-file redirection: the plugins_data scan at startup, those branches of the fsAppendPathComponent redirect, and
// those branches of the fsGetFilesWithExtension listing hook. The map, VO and bik branches are not.
#include "hades2/plugin_file_registry.hpp"
#include "sjson_overlay.hpp"

#include <climits>
#include <cstring>
#include <string/string.hpp>
#include <unordered_set>
#include <file_manager/file_manager.hpp>
#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

using namespace big; // h2macos: main.cpp is inside "using namespace big" upstream

int ends_with(const char *str, const char *suffix)
{
	if (!str || !suffix)
	{
		return 0;
	}
	size_t lenstr    = strlen(str);
	size_t lensuffix = strlen(suffix);
	if (lensuffix > lenstr)
	{
		return 0;
	}
	return strncmp(str + lenstr - lensuffix, suffix, lensuffix) == 0;
}

static bool extension_matches(const char *first, const char *second)
{
	auto get_extension = [](const char *str) -> std::string_view
	{
		size_t len = strlen(str);
		std::string_view ext;
		for (size_t i = 0; i < len; i++)
		{
			if (str[i] == '.')
			{
				ext = std::string_view(&str[i], &str[len - 1]);
			}
		}

		return ext;
	};

	std::string_view first_ext  = get_extension(first);
	std::string_view second_ext = get_extension(second);

	if (first_ext.empty() && second_ext.empty())
	{
		return true;
	}

	if (first_ext.empty() || second_ext.empty())
	{
		return false;
	}

	return !strcmp(first_ext.data(), second_ext.data());
}

std::unordered_map<std::string, std::string> additional_granny_files;
std::unordered_map<std::string, resolution_file_paths> additional_package_files;
std::shared_mutex g_plugin_files_mutex;

static void hook_fsAppendPathComponent(const char *basePath, const char *pathComponent, char *output /*size: 512*/)
{
	//g_current_custom_package_stem = "";

	big::g_hooking->get_original<hook_fsAppendPathComponent>()(basePath, pathComponent, output);

	if (strlen(pathComponent) > 0)
	{
		{
			std::shared_lock lock(g_plugin_files_mutex);
			for (const auto &[filename, paths] : additional_package_files)
			{
				if (strstr(pathComponent, filename.c_str()) && extension_matches(pathComponent, filename.c_str()))
				{
					// The engine has already resolved which resolution it wants, so pick the matching copy.
					const std::string& resolved = paths.resolve(output);
					if (resolved.empty())
					{
						break;
					}

					LOG(DEBUG) << pathComponent << " | " << filename << " | " << resolved;
					strcpy(output, resolved.c_str());
					break;
				}
			}
		}

		{
			std::shared_lock lock(g_plugin_files_mutex);
			for (const auto &[filename, full_file_path] : additional_granny_files)
			{
				if (strcmp(pathComponent, filename.c_str()) == 0)
				{
					LOG(DEBUG) << pathComponent << " | " << filename << " | " << full_file_path;

					strcpy(output, full_file_path.c_str());
					break;
				}
			}
		}

		// h2macos: the map, VO and bik redirects that come here upstream are not ported yet.

		// SJSON overlay: Redirect file paths to the mod's SJSON data directory.
		std::string normalized_output = sjson_overlay::normalize_path(output);
		std::string lower_output = big::string::to_lower(normalized_output);
		auto content_pos = lower_output.rfind("content/");
		if (content_pos != std::string::npos)
		{
			std::string logical_path = normalized_output.substr(content_pos + 8); // len("content/") = 8
			std::string redirect_abspath = sjson_overlay::lookup_overlay_path(logical_path);
			if (!redirect_abspath.empty())
			{
				LOG(DEBUG) << pathComponent << " | " << logical_path << " | " << redirect_abspath;

				strcpy(output, redirect_abspath.c_str());
			}
		}
	}
}

// h2macos: the game's eastl::vector<eastl::basic_string<char, eastl::allocator_forge>> (The Forge's EASTL), read and
// appended to without EASTL headers. Layout checked in the Mac fsGetFilesWithExtension (0x1002013d4-0x1002014f0):
// a string is 24 bytes, inline (up to 23 chars, byte 0x17 = 23 - size) or, when byte 0x17 has its sign bit set, on
// the heap as {char* data, size, capacity | 1<<63}. Appending calls the game's own
// vector::DoInsertValueEnd<char const*&>, which grows the vector and builds the string with the game's allocator.
namespace eastl
{
	struct string
	{
		char m_storage[0x18];

		const char *c_str() const
		{
			return (int8_t)m_storage[0x17] < 0 ? *(char *const *)m_storage : m_storage;
		}
	};
	static_assert(sizeof(string) == 0x18);

	template<typename T>
	struct vector
	{
		T *mpBegin;
		T *mpEnd;
		T *mpCapacity;

		T *begin() const
		{
			return mpBegin;
		}

		T *end() const
		{
			return mpEnd;
		}

		void push_back(const char *value)
		{
			static_assert(std::is_same_v<T, string>);
			static auto DoInsertValueEnd = big::hades2_symbol_to_address
			    ["void eastl::vector<eastl::basic_string<char, eastl::allocator_forge>, eastl::allocator_forge>::DoInsertValueEnd<char const*&>"]
			        .as_func<void(vector *, const char **)>();
			if (!DoInsertValueEnd)
			{
				LOG(ERROR) << "eastl::vector<eastl::string>::DoInsertValueEnd not found; cannot add '" << value << "' to the listing";
				return;
			}
			DoInsertValueEnd(this, &value);
		}
	};
} // namespace eastl

// h2macos: ResourceDirectory is an enum passed in w0 (upstream: PVOID). fsGetResourceDirectory is inlined on Mac:
// fsGetFilesWithExtension reads gResourceDirectories[dir], 0x210-byte entries with the path at +0x8 (0x100200f38).
static const char *h2_get_resource_directory(int resourceDir)
{
	static auto table = big::hades2_symbol_to_address["gResourceDirectories"];
	if (!table || resourceDir < 0)
	{
		return nullptr;
	}
	return table.as<const char *>() + (size_t)resourceDir * 0x210 + 0x8;
}

static void hook_fsGetFilesWithExtension(int resourceDir, const char *subDirectory, const char *extension, eastl::vector<eastl::string> *out)
{
	big::g_hooking->get_original<hook_fsGetFilesWithExtension>()(resourceDir, subDirectory, extension, out);

	// Resolve the ResourceDirectory to its physical path so we can match the correct sjson files (and not include those that belong to a different group)
	std::string resolved_base_dir;
	{
		// h2macos: h2_get_resource_directory in place of fsGetResourceDirectory (inlined on Mac).
		const char* base = h2_get_resource_directory(resourceDir);
		if (base)
		{
			resolved_base_dir = sjson_overlay::normalize_path(base);
		}
	}

	bool has_pkg_manifest = false;
	bool has_pkg          = false;
	bool has_gpk          = false;
	for (const auto &xd : *out)
	{
		if (ends_with(xd.c_str(), ".pkg_manifest"))
		{
			has_pkg_manifest = true;
		}

		if (ends_with(xd.c_str(), ".pkg"))
		{
			has_pkg = true;
		}

		if (ends_with(xd.c_str(), ".gpk"))
		{
			has_gpk = true;
		}
	}

	{
		std::shared_lock lock(g_plugin_files_mutex);
		if (has_pkg_manifest)
		{
			for (const auto &[filename, paths] : additional_package_files)
			{
				if (ends_with(filename.c_str(), ".pkg_manifest"))
				{
					out->push_back(filename.c_str());
				}
			}
		}

		if (has_pkg)
		{
			for (const auto &[filename, paths] : additional_package_files)
			{
				if (ends_with(filename.c_str(), ".pkg"))
				{
					out->push_back(filename.c_str());
				}
			}
		}

		if (has_gpk)
		{
			for (const auto &[filename, full_file_path] : additional_granny_files)
			{
				out->push_back(filename.c_str());
			}
		}
	}

	// h2macos: the map, VO and bik injections that come here upstream are not ported yet.

	// SJSON overlay: inject additional .sjson files into the engine's enumeration
	if (subDirectory && extension)
	{
		if (extension[0] == '\0')
		{
			return;
		}

		std::string ext_clean(extension);
		if (ext_clean.size() > 1 && ext_clean[0] == '*')
		{
			ext_clean = ext_clean.substr(1);
		}

		std::string normalized_subdir = sjson_overlay::normalize_path(subDirectory);

		if (ext_clean != ".sjson")
		{
			return;
		}

		// Determine the engine's target directory relative to Content/Game/ so we can match overlay files.
		// resolved_base_dir is the physical path the engine is scanning (e.g. "C:/.../Content/Game/Animations").
		// We extract the part after "Content/Game/" to get e.g. "Animations".
		std::string engine_game_subdir;
		if (!resolved_base_dir.empty())
		{
			std::string lower_base = big::string::to_lower(resolved_base_dir);

			auto game_pos = lower_base.find("content/game/");
			if (game_pos != std::string::npos)
			{
				engine_game_subdir = resolved_base_dir.substr(game_pos + 13);
			}
		}

		// Combine engine base subdir with the subDirectory parameter for nested scans (e.g. Text/{lang})
		std::string full_engine_subdir = engine_game_subdir;
		if (!normalized_subdir.empty())
		{
			if (!full_engine_subdir.empty())
			{
				full_engine_subdir += "/" + normalized_subdir;
			}
			else
			{
				full_engine_subdir = normalized_subdir;
			}
		}

		// Mark using the full logical directory (game/<subdir>) so it matches the keys used by register_content_file for late-registration warnings
		sjson_overlay::mark_directory_enumerated("game/" + full_engine_subdir, ext_clean);

		// Match overlay files whose directory matches the engine's target
		{
			std::unordered_set<std::string> existing;
			for (const auto& existing_file : *out)
			{
				existing.insert(existing_file.c_str());
			}

			std::shared_lock lock(sjson_overlay::g_overlay_mutex);
			for (const auto& [relpath, abspath] : sjson_overlay::g_path_index)
			{
				// relpath is like "Game/Animations/Foo.sjson" - strip "Game/" prefix
				std::string normalized_relpath = sjson_overlay::normalize_path(relpath);
				if (!normalized_relpath.starts_with("Game/"))
				{
					continue;
				}
				std::string game_relative = normalized_relpath.substr(5); // e.g. "Animations/Foo.sjson"

				// Check extension
				auto dot_pos = game_relative.rfind('.');
				if (dot_pos == std::string::npos || game_relative.substr(dot_pos) != ext_clean)
				{
					continue;
				}

				// Extract file's directory and filename
				auto slash_pos = game_relative.rfind('/');
				std::string file_subdir;
				std::string filename;
				if (slash_pos != std::string::npos)
				{
					file_subdir = game_relative.substr(0, slash_pos);
					filename = game_relative.substr(slash_pos + 1);
				}
				else
				{
					file_subdir = "";
					filename = game_relative;
				}

				// Case-insensitive directory comparison
				std::string lower_file_subdir = big::string::to_lower(file_subdir);
				std::string lower_full_engine_subdir = big::string::to_lower(full_engine_subdir);

				if (lower_file_subdir != lower_full_engine_subdir)
				{
					continue;
				}

				// Build the entry in the format the engine expects
				// h2macos: joined with '/', as the Mac engine joins its own entries (fsAppendPathComponent); upstream
				// uses "\\", the Windows engine's separator.
				std::string entry_to_inject;
				if (!normalized_subdir.empty())
				{
					entry_to_inject = normalized_subdir + "/" + filename;
				}
				else
				{
					entry_to_inject = filename;
				}

				if (existing.find(entry_to_inject) == existing.end())
				{
					out->push_back(entry_to_inject.c_str());
					existing.insert(entry_to_inject);
					// h2macos: logged so the injection is visible (upstream logs nothing here).
					LOG(DEBUG) << "[SJSON] Added '" << entry_to_inject << "' to the listing of '" << full_engine_subdir << "' (" << abspath << ")";
				}
				else
				{
					LOG(ERROR) << "[SJSON] File '" << abspath << "' has the same name as the vanilla file '" << relpath
					           << "' and would replace it when loaded. Skipping it to keep the vanilla content intact. "
					           << "Give the file a unique name, ideally including your AuthorName-ModName.";
				}
			}
		}
	}
}

// h2macos: upstream runs this inline in its startup (main.cpp:3330-3360) and installs the hook at main.cpp:3207.
void h2_init_plugin_files()
{
		auto scan_path = g_file_manager.get_project_folder("plugins_data").get_path();
	try
	{
		for (const auto& entry : std::filesystem::recursive_directory_iterator(scan_path, std::filesystem::directory_options::follow_directory_symlink))
		{
			scan_path = entry.path();
			// Registering a file the engine already has replaces the vanilla one, since the redirect matches on filename.
			if (std::filesystem::path vanilla_path;
			    sjson_overlay::replaces_vanilla_file((char*)entry.path().u8string().c_str(), vanilla_path))
			{
				LOG(ERROR) << "File '" << (char*)entry.path().u8string().c_str() << "' has the same name as the vanilla file '"
				           << (char*)vanilla_path.u8string().c_str()
				           << "' and would replace it when loaded. Skipping it to keep the vanilla content intact. "
				           << "Give the file a unique name, ideally including your AuthorName-ModName.";
				continue;
			}

			if (entry.path().extension() == ".pkg" || entry.path().extension() == ".pkg_manifest")
			{
				auto package_filename = std::string((char *)entry.path().filename().u8string().c_str());
				auto parent_dir       = std::string((char *)entry.path().parent_path().filename().u8string().c_str());
				auto full_path        = std::string((char *)entry.path().u8string().c_str());

				additional_package_files[package_filename].add(parent_dir, full_path);

				LOG(INFO) << "Adding to package files: " << full_path;
			}
			else if (ends_with((char *)entry.path().u8string().c_str(), ".gpk"))
			{
				additional_granny_files.emplace((char *)entry.path().filename().u8string().c_str(),
				                                (char *)entry.path().u8string().c_str());

				LOG(INFO) << "Adding to granny files: " << (char *)entry.path().u8string().c_str();
			}
		}
	}
		catch (const std::filesystem::filesystem_error& exception)
	{
		const auto& path = exception.path1().empty() ? scan_path : exception.path1();
		const auto& error = exception.code();
		const auto message = std::format(
		    "Hell2Modding could not scan mod files at:\n{}\n\n{} ({}:{}){}"
		    "\n\nSee ~/Library/Application Support/h2macos/LogOutput.log for details.", // h2macos: mod root (ADR 0004)
		    (const char*)path.u8string().c_str(),
		    error.message(),
		    error.category().name(),
		    error.value(),
		    path.native().size() >= PATH_MAX ? "\n\nThe path may be too long. Try moving your profile folder elsewhere." : ""); // h2macos: PATH_MAX

		LOG(ERROR) << message;
		Logger::FlushQueue();

		// h2macos: no MessageBoxW/TerminateProcess; the message is logged and flushed above, then abort.
		std::abort();
	}

	// Hell2Modding main.cpp:3483: scan plugins_data/*/Hell2Modding-SJSON/ for overlay files.
	sjson_overlay::scan_all_plugin_content_directories(g_file_manager.get_project_folder("plugins_data").get_path());

	// Hell2Modding main.cpp:3138-3148.
	{
		static auto ptr = big::hades2_symbol_to_address["fsGetFilesWithExtension"];
		if (ptr)
		{
			static auto ptr_func = ptr;

			static auto hook_ = hooking::detour_hook_helper::add_queue<hook_fsGetFilesWithExtension>(
			    "fsGetFilesWithExtension for mod plugin_data files",
			    ptr_func);
		}
	}

	static auto fsAppendPathComponent_ptr = big::hades2_symbol_to_address["fsAppendPathComponent"];
	if (fsAppendPathComponent_ptr)
	{
		static auto hook_once = big::hooking::detour_hook_helper::add_queue<hook_fsAppendPathComponent>(
		    "hook_fsAppendPathComponent for mod plugin_data files",
		    fsAppendPathComponent_ptr);
	}
	else
	{
		LOG(ERROR) << "hook_fsAppendPathComponent for mod plugin_data files failure";
	}
}
