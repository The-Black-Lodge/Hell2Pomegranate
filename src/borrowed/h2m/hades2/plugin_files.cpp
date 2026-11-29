// h2macos: borrowed in part from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE).
// Divergences are marked "h2macos:".
//
// h2macos: only the package (.pkg / .pkg_manifest) part of upstream's plugin-file redirection is ported so far:
// the plugins_data scan at startup and the matching branch of the fsAppendPathComponent redirect. The granny (.gpk),
// map, VO, bik and SJSON-overlay branches, and the fsGetFilesWithExtension listing hook (it fills an
// eastl::vector<eastl::string>, whose Mac allocator ABI is unverified), are not.
#include "hades2/plugin_file_registry.hpp"
#include "sjson_overlay.hpp"

#include <climits>
#include <cstring>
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

		// h2macos: the granny, map, VO, bik and SJSON-overlay redirects that follow upstream are not ported yet.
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
