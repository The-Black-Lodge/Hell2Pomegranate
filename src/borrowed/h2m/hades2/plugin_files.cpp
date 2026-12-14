// Hell2Pomegranate: borrowed in part from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE).
// Divergences are marked "Hell2Pomegranate:".
//
// Hell2Pomegranate: upstream's plugin-file redirection: the plugins_data scan at startup, the fsAppendPathComponent redirect,
// the fsGetFilesWithExtension listing hook and the BinkOpen hook, for packages (.pkg / .pkg_manifest), granny (.gpk),
// maps (.map_text / .thing_bin), voice-over (.fsb / .txt), movies (.bik / .bik_atlas) and the SJSON overlay.
#include "fatal.h" // Hell2Pomegranate
#include "hell2pomegranate/game_path.hpp" // Hell2Pomegranate
#include "crash_report.h"                   // Hell2Pomegranate: crash reports (#81)
#include "hades2/plugin_file_registry.hpp"
#include "sjson_overlay.hpp"
#include "hell2pomegranate/dev_data_session.hpp" // Hell2Pomegranate: the data folders of the session (#117)
#include "hell2pomegranate/mod_files.hpp"        // Hell2Pomegranate: full mod paths and file lists (#33, #144, #145)

#include <climits>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <unistd.h>
#include <string/string.hpp>
#include <unordered_set>
#include <file_manager/file_manager.hpp>
#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

using namespace big; // Hell2Pomegranate: main.cpp is inside "using namespace big" upstream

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

// Lua: Enforce AuthorName-ModName to be part of the std::filesystem::path.filename() of the file.
// See the binding data.cpp file for the implementation.
std::unordered_map<std::string, resolution_file_paths> additional_package_files;

std::unordered_map<std::string, std::string> additional_granny_files;

std::unordered_map<std::string, std::string> additional_map_files;

vo_file_registry additional_vo_files;

std::unordered_map<std::string, resolution_file_paths> additional_bik_files;

// Guards runtime writes (register_plugin_file from Lua) against concurrent reads in hooks.
std::shared_mutex g_plugin_files_mutex;

// Simple glob match supporting a single '*' wildcard (e.g. "F_*.map_text")
static bool glob_match(const std::string& pattern, const std::string& str)
{
	auto star = pattern.find('*');
	if (star == std::string::npos)
	{
		return pattern == str;
	}

	auto prefix = pattern.substr(0, star);
	auto suffix = pattern.substr(star + 1);
	return str.size() >= prefix.size() + suffix.size()
	    && str.compare(0, prefix.size(), prefix) == 0
	    && str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// Hook directly on bink2w64.dll's BinkOpen to intercept ALL bik file open calls.
// The engine calls BinkOpen from multiple code paths (OpenBinkUtf8, Movie::Load, etc.).
// BinkOpen may receive truncated or mixed-separator paths.
// We extract the filename, look it up in additional_bik_files, and use
// SetCurrentDirectoryW + BinkOpen(filename_only) which works reliably on all platforms.
// Hell2Pomegranate: BinkOpen is exported by the game's libBink2MacArm64.dylib (found with dlsym), and chdir/getcwd stand in
// for SetCurrentDirectoryW/GetCurrentDirectoryW.
static std::mutex g_bik_cwd_mutex;

static void* hook_BinkOpen(const char* filename, unsigned int flags)
{
	if (filename)
	{
		std::string bik_filename = std::filesystem::path(filename).filename().string();

		std::string absolute_bik_path;
		{
			std::shared_lock lock(g_plugin_files_mutex);
			auto it = additional_bik_files.find(bik_filename);
			if (it != additional_bik_files.end() && ends_with(bik_filename.c_str(), ".bik"))
			{
				absolute_bik_path = it->second.resolve(filename);
			}
		}

		if (!absolute_bik_path.empty())
		{
			std::filesystem::path bik_path(absolute_bik_path);
			std::string parent_dir    = bik_path.parent_path().string();
			std::string bik_name_only = bik_path.filename().string();

			if (!parent_dir.empty() && !bik_name_only.empty())
			{
				std::lock_guard<std::mutex> cwd_lock(g_bik_cwd_mutex);

				char prev_cwd[PATH_MAX];
				const bool have_cwd = getcwd(prev_cwd, sizeof(prev_cwd)) != nullptr;
				// Do not chdir when the old folder cannot be saved. That would leave the game in the bik folder.
				if (!have_cwd)
				{
					LOG(WARNING) << "getcwd failed, so the bik file was not opened from its folder";
				}
				else if (chdir(parent_dir.c_str()) == 0)
				{
					void* result = big::g_hooking->get_original<hook_BinkOpen>()(bik_name_only.c_str(), flags);
					chdir(prev_cwd);
					if (result)
					{
						return result;
					}
					LOG(WARNING) << "BinkOpen failed for mod file: " << absolute_bik_path;
				}
				else
				{
					LOG(WARNING) << "chdir failed for bik parent dir: " << parent_dir;
				}
			}
		}
	}

	return big::g_hooking->get_original<hook_BinkOpen>()(filename, flags);
}

// Hell2Pomegranate: upstream copies the path without checking its length. If it doesn't fit, this keeps the game's own path.
static bool use_mod_path(char *output, const std::string& path)
{
	if (h2_copy_game_path(output, path))
	{
		return true;
	}
	LOG(ERROR) << "This mod file was not used because its path is too long (" << path.size() << " bytes, and the maximum is "
	           << k_game_path_size - 1 << "): " << path;
	return false;
}

static void hook_fsAppendPathComponent(const char *basePath, const char *pathComponent, char *output /*size: 512*/)
{
	//g_current_custom_package_stem = "";

	big::g_hooking->get_original<hook_fsAppendPathComponent>()(basePath, pathComponent, output);

	// Hell2Pomegranate: an absolute path into the mod root is used as is, if the file is there (#33). The game keeps a path
	// this redirect handed it (fsGetFilesWithExtension joins each name it finds, at 0x100201470, so its *.gpk list has
	// AspectYoungMel's .../plugins_data/.../Axe.gpk) and later joins it to a base folder again; The Forge on Mac appends it
	// ("GR2/_Optimized//Users/..."), so the open fails with "Could not open Granny Packfile". Package and bank loads by
	// absolute path hit the same join.
	// If nothing is at the path, the search by file name below continues, as it does in Hell2Modding src/main.cpp:1912
	// (#144). Some mods use plugins_data/<guid>/<guid>.pkg, but their package is one folder deeper.
	// Hell2Pomegranate: dev mode (#117). The local data folders count as mod roots too, so a package or a bank that a
	// local mod loads by its absolute path is used as it is.
	bool missing_mod_path = false;
	std::string joined_path;
	{
		static const std::vector<std::string> mod_roots = []
		{
			std::vector<std::string> roots{(char *)g_file_manager.get_project_folder("plugins_data").get_path().u8string().c_str()};
			for (const auto& root : h2_dev_data::current().plan.local_roots)
			{
				roots.emplace_back((char *)root.u8string().c_str());
			}
			return roots;
		}();
		switch (h2_mod_files::check_full_path(pathComponent, mod_roots))
		{
		case h2_mod_files::full_path_kind::there:
			if (use_mod_path(output, pathComponent))
			{
				return;
			}
			break;
		case h2_mod_files::full_path_kind::missing:
			missing_mod_path = true;
			joined_path      = output;
			break;
		case h2_mod_files::full_path_kind::not_mod_path: break;
		}
	}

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
					use_mod_path(output, resolved);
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

					use_mod_path(output, full_file_path);
					break;
				}
			}
		}

		{
			std::shared_lock lock(g_plugin_files_mutex);
			auto it = additional_map_files.find(pathComponent);
			if (it != additional_map_files.end())
			{
				LOG(DEBUG) << pathComponent << " | " << it->first << " | " << it->second;

				use_mod_path(output, it->second);
			}
		}

		// VO files: pathComponent includes subdir prefix (e.g. "VO\Zagreus.fsb"), match by filename
		{
			std::shared_lock lock(g_plugin_files_mutex);
			std::string vo_filename = std::filesystem::path(pathComponent).filename().string();

			if (ends_with(vo_filename.c_str(), ".fsb"))
			{
				auto it = additional_vo_files.fsb_files.find(vo_filename);
				if (it != additional_vo_files.fsb_files.end())
				{
					LOG(DEBUG) << pathComponent << " | " << it->first << " | " << it->second;
					use_mod_path(output, it->second);
				}
			}
			else if (ends_with(vo_filename.c_str(), ".txt"))
			{
				auto it = additional_vo_files.txt_files.find(vo_filename);
				if (it != additional_vo_files.txt_files.end())
				{
					LOG(DEBUG) << pathComponent << " | " << it->first << " | " << it->second;
					use_mod_path(output, it->second);
				}
			}
		}

		// Bik files: match by filename for both .bik_atlas (engine I/O) and .bik (path stored in BinkFile::mFile via ReadBink)
		{
			std::shared_lock lock(g_plugin_files_mutex);
			std::string bik_lookup = std::filesystem::path(pathComponent).filename().string();

			auto it = additional_bik_files.find(bik_lookup);
			if (it != additional_bik_files.end())
			{
				// Use the already-resolved output to determine which resolution the engine requested
				const std::string& resolved = it->second.resolve(output);
				if (!resolved.empty() && use_mod_path(output, resolved))
				{
					return;
				}
			}
		}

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

				use_mod_path(output, redirect_abspath);
			}
		}
	}

	// Hell2Pomegranate: the search found no file for the missing path. Give the game the path that the mod used, not the
	// path joined to a base folder, so the error in Hades II.log shows the correct path (#144).
	if (missing_mod_path && joined_path == output)
	{
		use_mod_path(output, pathComponent);
	}
}

// Hell2Pomegranate: the game's eastl::vector<eastl::basic_string<char, eastl::allocator_forge>> (The Forge's EASTL), read and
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

// Hell2Pomegranate: ResourceDirectory is an enum passed in w0 (upstream: PVOID). fsGetResourceDirectory is inlined on Mac:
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
		// Hell2Pomegranate: h2_get_resource_directory in place of fsGetResourceDirectory (inlined on Mac).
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
			// Hell2Pomegranate: add a name only if the list does not have that file (#145). Upstream adds all of them
			// (src/main.cpp:2080). For a mod file that replaces a game file, the list already has an entry, and the
			// redirect made it the full path of the mod file. Thus this compares file names, not the full entries. With
			// two entries, the game puts each model in the 10 MB static vertex pool two times, and the pool becomes full.
			std::vector<std::string_view> listed;
			for (const auto& f : *out)
			{
				listed.emplace_back(f.c_str());
			}
			// push_back can move the list, so the names are complete before the first one is added.
			for (const auto& filename : h2_mod_files::names_not_in_list(listed, additional_granny_files))
			{
				out->push_back(filename.c_str());
			}
		}
	}

	// Map file injection: inject additional map files when engine enumerates .map_text files
	// The engine uses glob patterns (e.g. "X_*.map_text", "RoomOpening.map_text") to find maps per MapGroup
	if (extension && ends_with(extension, ".map_text"))
	{
		std::string pattern(extension);
		std::unordered_set<std::string> existing;
		for (const auto& f : *out)
		{
			existing.insert(f.c_str());
		}

		std::shared_lock lock(g_plugin_files_mutex);
		for (const auto& [filename, filepath] : additional_map_files)
		{
			if (ends_with(filename.c_str(), ".map_text")
			    && glob_match(pattern, filename)
			    && existing.find(filename) == existing.end())
			{
				out->push_back(filename.c_str());
				existing.insert(filename);
			}
		}
	}

	// VO file injection: inject additional .fsb files when engine enumerates voiceover files
	// The engine scans Audio/Desktop/ with subDirectory="VO" and extension="*.fsb"
	if (extension && ends_with(extension, ".fsb"))
	{
		std::string subdir_str = subDirectory ? subDirectory : "";
		std::unordered_set<std::string> existing;
		for (const auto& f : *out)
		{
			existing.insert(f.c_str());
		}

		std::shared_lock lock(g_plugin_files_mutex);
		for (const auto& [filename, filepath] : additional_vo_files.fsb_files)
		{

			// Build entry with subdir prefix if present (engine expects "VO\\filename.fsb")
			// Hell2Pomegranate: joined with '/', as the Mac engine joins its own entries (fsAppendPathComponent).
			std::string entry = subdir_str.empty() ? filename : subdir_str + "/" + filename;

			if (existing.find(entry) == existing.end())
			{
				out->push_back(entry.c_str());
				existing.insert(entry);
			}
		}
	}

	// Bik atlas injection: inject additional .bik_atlas files when engine enumerates movie manifests
	// The engine scans Content/Movies/{resolution}/ with extension "*.bik_atlas"
	if (extension && ends_with(extension, ".bik_atlas"))
	{
		std::unordered_set<std::string> existing;
		for (const auto& f : *out)
		{
			existing.insert(f.c_str());
		}

		std::shared_lock lock(g_plugin_files_mutex);
		for (const auto& [filename, _] : additional_bik_files)
		{
			if (ends_with(filename.c_str(), ".bik_atlas") && existing.find(filename) == existing.end())
			{
				out->push_back(filename.c_str());
				existing.insert(filename);
			}
		}
	}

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
				// Hell2Pomegranate: joined with '/', as the Mac engine joins its own entries (fsAppendPathComponent); upstream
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
					// Hell2Pomegranate: logged so the injection is visible (upstream logs nothing here).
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

// Hell2Pomegranate: upstream runs this inline in its startup (main.cpp:3330-3360) and installs the hook at main.cpp:3207.
void h2_init_plugin_files()
{
		auto scan_path = g_file_manager.get_project_folder("plugins_data").get_path();
	// Hell2Pomegranate: dev mode (#117). The installed scan skips the data folder of a replaced mod whose local mod
	// has its own data folder, and the local data folders are scanned after it. See dev_data_session.hpp.
	const auto& dev_plan = h2_dev_data::current().plan;
	// Hell2Pomegranate: the body of the upstream loop, so the installed scan and the local scans register a file the
	// same way (#117).
	const auto register_entry = [](const std::filesystem::directory_entry& entry)
	{
			// Registering a file the engine already has replaces the vanilla one, since the redirect matches on filename.
			if (std::filesystem::path vanilla_path;
			    sjson_overlay::replaces_vanilla_file((char*)entry.path().u8string().c_str(), vanilla_path))
			{
				LOG(ERROR) << "File '" << (char*)entry.path().u8string().c_str() << "' has the same name as the vanilla file '"
				           << (char*)vanilla_path.u8string().c_str()
				           << "' and would replace it when loaded. Skipping it to keep the vanilla content intact. "
				           << "Give the file a unique name, ideally including your AuthorName-ModName.";
				return;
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
			else if (entry.path().extension() == ".map_text" || entry.path().extension() == ".thing_bin")
			{
				additional_map_files.emplace((char *)entry.path().filename().u8string().c_str(),
				                             (char *)entry.path().u8string().c_str());

				LOG(INFO) << "Adding to map files: " << (char *)entry.path().u8string().c_str();
			}
			else if (entry.path().extension() == ".fsb")
			{
				const auto stem = std::string((char*)entry.path().stem().u8string().c_str());
				if (!validate_vo_bank_name(stem))
				{
					LOG(WARNING) << "Custom voice banks may only have the first letter capitalized, "
					                "except when containing \"Field\" or \"Keepsake\" which must always be capitalized. "
					                "Otherwise the engine will not be able to resolve your cues. "
					                "The voice bank that failed validation and will not be added: \"" << stem << "\"";
				}
				else
				{
					additional_vo_files.fsb_files.emplace((char *)entry.path().filename().u8string().c_str(),
					                                      (char *)entry.path().u8string().c_str());

					LOG(INFO) << "Adding to VO files: " << (char *)entry.path().u8string().c_str();
				}
			}
			else if (entry.path().extension() == ".bik" || entry.path().extension() == ".bik_atlas")
			{
				auto bik_filename = std::string((char *)entry.path().filename().u8string().c_str());
				auto parent_dir   = std::string((char *)entry.path().parent_path().filename().u8string().c_str());
				auto full_path    = std::string((char *)entry.path().u8string().c_str());

				auto& bik = additional_bik_files[bik_filename];
				bik.add(parent_dir, full_path);

				LOG(INFO) << "Adding to bik files: " << full_path;
			}
	};

	try
	{
		const auto plugins_data_root = scan_path;
		for (auto it = std::filesystem::recursive_directory_iterator(plugins_data_root, std::filesystem::directory_options::follow_directory_symlink);
		     it != std::filesystem::recursive_directory_iterator();
		     ++it)
		{
			const auto& entry = *it;
			scan_path         = entry.path();
			// Hell2Pomegranate: dev mode (#117). Skip the installed data of a replaced mod; its local data folder
			// is scanned below.
			if (it.depth() == 0 && dev_plan.skip_names.contains(std::string((char *)entry.path().filename().u8string().c_str())))
			{
				it.disable_recursion_pending();
				LOG(INFO) << "Dev mode: the scan skips the installed data folder " << (char *)entry.path().u8string().c_str()
				          << ", because a local mod replaces it.";
				continue;
			}
			register_entry(entry);
		}
	}
		catch (const std::filesystem::filesystem_error& exception)
	{
		const auto& path = exception.path1().empty() ? scan_path : exception.path1();
		const auto& error = exception.code();
		const auto message = std::format(
		    "Hell2Modding could not scan mod files at:\n{}\n\n{} ({}:{}){}"
		    "\n\nSee ~/Library/Application Support/Hell2Pomegranate/LogOutput.log for details.", // Hell2Pomegranate: mod root (ADR 0004)
		    (const char*)path.u8string().c_str(),
		    error.message(),
		    error.category().name(),
		    error.value(),
		    path.native().size() >= PATH_MAX ? "\n\nThe path may be too long. Try moving your profile folder elsewhere." : ""); // Hell2Pomegranate: PATH_MAX

		LOG(ERROR) << message;
		Logger::FlushQueue();

		// Hell2Pomegranate: MessageBoxW then TerminateProcess in Hell2Modding src/main.cpp:3419-3421. Here a crash
		// report is written (#81), then an alert is shown before the stop.
		h2_crash_report_event("Stop", message.c_str(), nullptr);
		h2_fatal_stop(message.c_str());
	}

	// Hell2Pomegranate: dev mode (#117). The local data folders, after the installed scan. A local folder is not
	// followed through links (the CLAUDE.md rule), and a read problem gives a warning, not a stop: a bad project
	// folder must not stop the game.
	for (const auto& root : dev_plan.local_roots)
	{
		std::error_code ec;
		if (!std::filesystem::is_directory(root, ec) || ec)
		{
			continue; // a data folder that is not there has no files to add
		}
		LOG(INFO) << "Dev mode: scanning the local data folder " << (char *)root.u8string().c_str();
		for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
		     !ec && it != end;
		     it.increment(ec))
		{
			std::error_code link_ec;
			if (it->is_symlink(link_ec) || link_ec)
			{
				continue; // never follow a link in a local folder
			}
			register_entry(*it);
		}
		if (ec)
		{
			LOG(WARNING) << "Dev mode: cannot read all of the local data folder " << (char *)root.u8string().c_str() << ": "
			             << ec.message() << ". Some of its files are not added.";
		}
	}

	// Register .txt companions for each discovered .fsb.
	// The .txt must be co-located with its .fsb (same directory, same stem).
	// We don't register all .txt files as they may be unrelated to a voiceover.
	{
		for (const auto& [filename, abspath] : additional_vo_files.fsb_files)
		{
			auto txt_path = std::filesystem::path(abspath);
			txt_path.replace_extension(".txt");
			if (std::filesystem::exists(txt_path))
			{
				additional_vo_files.txt_files.emplace((char *)txt_path.filename().u8string().c_str(),
				                                      (char *)txt_path.u8string().c_str());
			}
		}
	}

	// Validate file pairs: warn if either half of a required pair is missing
	auto validate_file_pairs = [](const auto& files_a,
	                              const char* ext_a,
	                              const auto& files_b,
	                              const char* ext_b)
	{
		std::unordered_set<std::string> stems_a, stems_b;
		for (const auto& [filename, _] : files_a)
		{
			if (ends_with(filename.c_str(), ext_a))
			{
				stems_a.insert(std::filesystem::path(filename).stem().string());
			}
		}
		for (const auto& [filename, _] : files_b)
		{
			if (ends_with(filename.c_str(), ext_b))
			{
				stems_b.insert(std::filesystem::path(filename).stem().string());
			}
		}
		for (const auto& stem : stems_a)
		{
			if (!stems_b.count(stem))
			{
				LOG(WARNING) << "File '" << stem << ext_a << "' has no matching " << ext_b << " pair";
			}
		}
		for (const auto& stem : stems_b)
		{
			if (!stems_a.count(stem))
			{
				LOG(WARNING) << "File '" << stem << ext_b << "' has no matching " << ext_a << " pair";
			}
		}
	};

	validate_file_pairs(additional_map_files, ".map_text", additional_map_files, ".thing_bin");
	validate_file_pairs(additional_vo_files.fsb_files, ".fsb", additional_vo_files.txt_files, ".txt");
	validate_file_pairs(additional_bik_files, ".bik", additional_bik_files, ".bik_atlas");

	// Hell2Pomegranate: the BinkOpen hook (upstream main.cpp:3166-3181 finds it in bink2w64.dll with GetProcAddress).
	if (void* bink_open = dlsym(RTLD_DEFAULT, "BinkOpen"))
	{
		static auto hook_ = big::hooking::detour_hook_helper::add_queue<hook_BinkOpen>("BinkOpen", bink_open);
	}
	else
	{
		LOG(ERROR) << "BinkOpen not found; mod movies (.bik) will not play";
	}

	// Hell2Modding main.cpp:3483: scan plugins_data/*/Hell2Modding-SJSON/ for overlay files.
	sjson_overlay::scan_all_plugin_content_directories(g_file_manager.get_project_folder("plugins_data").get_path(), dev_plan.skip_names);
	// Hell2Pomegranate: dev mode (#117). The SJSON folders of the local data folders, after the installed ones.
	for (const auto& root : dev_plan.local_roots)
	{
		std::error_code ec;
		const auto sjson_dir = root / sjson_overlay::SJSON_DATA_DIR_NAME;
		if (std::filesystem::is_directory(sjson_dir, ec) && !ec && !std::filesystem::is_symlink(sjson_dir, ec))
		{
			try
			{
				sjson_overlay::scan_content_directory(sjson_dir, false);
			}
			catch (const std::filesystem::filesystem_error& e)
			{
				LOG(WARNING) << "Dev mode: cannot read all of the SJSON folder " << (char *)sjson_dir.u8string().c_str() << ": "
				             << e.what();
			}
		}
	}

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
