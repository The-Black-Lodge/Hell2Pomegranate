// Hell2Pomegranate: the local mod scan (#107) and its lovely patch folders (#108). See local_mods.hpp.
#include "hell2pomegranate/local_mods.hpp"

#include "lua/module_info.hpp" // big::module_info (semver comes with it)

#include "logger/logger.hpp" // LOGF, like the other seam files
#include <toml.hpp>

#include <algorithm>
#include <chrono>
#include <atomic>
#include <cstdlib>
#include <format> // Hell2Pomegranate: std::format for the crash report line (#111)
#include <map>
#include <pwd.h>
#include <sys/clonefile.h> // clonefile for the dev data copy (#122)
#include <set>
#include <string>
#include <unistd.h>

namespace
{
	// The target strings the issue names, in their bare form. A target compares equal with or without a
	// leading "./", so "plugins" and "./plugins" are the same target.
	constexpr std::string_view k_plugins_target = "plugins";
	constexpr std::string_view k_root_target    = "";
	constexpr std::string_view k_data_target    = "plugins_data";
	constexpr std::string_view k_lovely_target  = "lovely";

	// "./plugins" and "plugins" both read as "plugins"; "./" and "." both read as the root.
	std::string normalized_target(std::string_view target)
	{
		if (target.starts_with("./"))
		{
			target = target.substr(2);
		}
		if (target == ".")
		{
			target = "";
		}
		return std::string(target);
	}

	bool is_target(std::string_view target, std::string_view name)
	{
		return normalized_target(target) == normalized_target(name);
	}

	std::string to_utf8(const std::filesystem::path& p)
	{
		const auto u8 = p.u8string();
		return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
	}

	std::string trimmed(std::string_view s)
	{
		while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
		{
			s.remove_prefix(1);
		}
		while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
		{
			s.remove_suffix(1);
		}
		return std::string(s);
	}

	// The string value of a TOML node, when it is a string. A null node or a node that is not a string gives an
	// empty string, so a non-string namespace or name reads as missing.
	std::string node_string(const toml::node* node)
	{
		if (!node)
		{
			return {};
		}
		const auto* str = node->as_string();
		return str ? trimmed(str->ref<std::string>()) : std::string{};
	}

	// The same for a node view. A null view gives an empty string too.
	std::string node_string(const toml::node_view<const toml::node>& view)
	{
		return node_string(view.node());
	}

	// True when the folder exists, is a real directory, and is not a link.
	bool is_real_directory(const std::filesystem::path& path)
	{
		std::error_code ec;
		const auto status = std::filesystem::symlink_status(path, ec);
		return !ec && status.type() == std::filesystem::file_type::directory;
	}

	// True when the file exists, is a regular file, and is not a link (the review fix: the scan never reads through a link).
	bool is_real_file(const std::filesystem::path& path)
	{
		std::error_code ec;
		const auto status = std::filesystem::symlink_status(path, ec);
		return !ec && status.type() == std::filesystem::file_type::regular;
	}

	// The path of a main.lua file inside a folder, or empty. Uses symlink_status so a link to main.lua fails.
	std::filesystem::path find_main_lua(const std::filesystem::path& folder)
	{
		auto main_lua = folder / "main.lua";
		if (is_real_file(main_lua))
		{
			return main_lua;
		}
		return {};
	}
} // namespace

namespace h2_local_mods
{
	std::filesystem::path home_folder()
	{
		if (const char* home = std::getenv("HOME"); home && *home)
		{
			return std::filesystem::path(home);
		}
		// $HOME is not set: the user database, as the issue says.
		if (const auto* pw = getpwuid(getuid()))
		{
			if (pw->pw_dir && *pw->pw_dir)
			{
				return std::filesystem::path(pw->pw_dir);
			}
		}
		return {};
	}

	std::filesystem::path expand_home(const std::filesystem::path& path)
	{
		const auto text = path.native();
		if (text == "~")
		{
			return home_folder();
		}
		if (text.starts_with("~/"))
		{
			const auto home = home_folder();
			if (home.empty())
			{
				return {};
			}
			return home / path.string().substr(2);
		}
		return path;
	}

	std::vector<std::filesystem::path> split_path_list(const std::string& value)
	{
		std::vector<std::filesystem::path> paths;
		size_t start = 0;
		while (start <= value.size())
		{
			size_t end = value.find(';', start);
			if (end == std::string::npos)
			{
				end = value.size();
			}
			const auto part = trimmed(std::string_view(value).substr(start, end - start));
			if (!part.empty())
			{
				paths.emplace_back(part);
			}
			if (end == value.size())
			{
				break;
			}
			start = end + 1;
		}
		return paths;
	}

	bool is_searchable(const std::filesystem::path& path)
	{
		const auto expanded = expand_home(path);
		return !expanded.empty() && expanded.is_absolute();
	}

	bool is_excluded(const std::filesystem::path& path, const std::vector<std::filesystem::path>& excludes)
	{
		for (const auto& exclude : excludes)
		{
			// Lexical comparison: path::lexically_relative, not the free relative(). The relative() overload
			// consults the file system and can follow links, and a link must not widen or shrink the rule (the
			// review fix).
			const auto relative = path.lexically_relative(exclude);
			if (relative.empty() || *(relative.begin()) != "..")
			{
				return true; // the path is the excluded folder or inside it
			}
		}
		return false;
	}

	// ---- thunderstore.toml rules ----

	bool parse_thunderstore_toml(const std::filesystem::path& toml_path, local_mod& mod, std::string& problem)
	{
		// parse_file takes a std::string path; on macOS that is the UTF-8 path text. This build uses TOML_EXCEPTIONS,
		// so a bad file throws toml::parse_error (hotkey.cpp does the same).
		toml::table table;
		try
		{
			table = toml::parse_file(to_utf8(toml_path));
		}
		catch (const std::exception& e)
		{
			problem = std::string("cannot parse the file: ") + e.what();
			return false;
		}

		const auto package_view = table["package"];
		const auto* package     = package_view.as_table();
		if (!package)
		{
			problem = "the file has no [package] table";
			return false;
		}

		const std::string namespace_name = node_string(package->operator[]("namespace"));
		const std::string name           = node_string(package->operator[]("name"));
		if (namespace_name.empty() || name.empty())
		{
			problem = "the file has no package.namespace or no package.name";
			return false;
		}

		mod.guid                          = namespace_name + "-" + name;
		mod.root                          = toml_path.parent_path();
		mod.module_info.m_guid            = mod.guid;
		mod.module_info.m_guid_with_version = mod.guid + "-" + node_string(package->operator[]("versionNumber"));

		mod.module_info.m_manifest.name           = mod.guid;
		mod.module_info.m_manifest.version_number = node_string(package->operator[]("versionNumber"));
		mod.module_info.m_manifest.description    = node_string(package->operator[]("description"));
		if (!mod.module_info.m_manifest.version_number.empty())
		{
			try
			{
				mod.module_info.m_manifest.version = semver::version::parse(mod.module_info.m_manifest.version_number);
			}
			catch (const std::exception&)
			{
				// A bad version number keeps the mod loading: the sort falls back to the version string.
			}
		}

		// The dependencies: "[package.dependencies]" entries are "namespace-name = \"version\"" pairs. The load
		// order uses the installed-mod string format "AuthorName-ModName-1.0.0", which is key and version joined.
		// The no-version list gets the key on its own, which the sort and the missing check use.
		if (const auto* dependencies = package->operator[]("dependencies").as_table(); dependencies)
		{
			for (const auto& [key, node] : *dependencies)
			{
				// key.str() is a string_view, so make a std::string before the joins.
				const std::string dep_key{ key.str() };
				const std::string version = node_string(toml::node_view{ node });
				if (version.empty())
				{
					mod.module_info.m_manifest.dependencies.push_back(dep_key);
					mod.module_info.m_manifest.dependencies_no_version_number.push_back(dep_key);
				}
				else
				{
					mod.module_info.m_manifest.dependencies.push_back(dep_key + "-" + version);
					mod.module_info.m_manifest.dependencies_no_version_number.push_back(dep_key);
				}
			}
		}

		// The [[build.copy]] entries. Each source is relative to the folder of the thunderstore.toml.
		std::vector<copy_entry> entries;
		if (const auto* copies = table["build"]["copy"].as_array(); copies && !copies->empty())
		{
			for (const auto& copy : *copies)
			{
				const auto* copy_table = copy.as_table();
				if (!copy_table)
				{
					continue;
				}
				copy_entry entry;
				entry.source = node_string(copy_table->operator[]("source"));
				entry.target = node_string(copy_table->operator[]("target"));
				if (!entry.source.empty())
				{
					entries.push_back(entry);
				}
			}
		}
		mod.copy_entries = entries; // kept so the caller can find the lovely source folder later
		return true;
	}

	std::filesystem::path find_scripts_dir(const std::filesystem::path& root,
	                                       const std::vector<copy_entry>& entries,
	                                       std::string& target)
	{
		target.clear();
		// Rule 1: the entry with target "./plugins".
		for (const auto& entry : entries)
		{
			if (is_target(entry.target, k_plugins_target))
			{
				target = entry.target;
				return root / entry.source;
			}
		}
		// Rule 2: the entries with target "./" that have main.lua.
		const copy_entry* first_root_entry = nullptr;
		for (const auto& entry : entries)
		{
			if (!is_target(entry.target, k_root_target))
			{
				continue;
			}
			if (!first_root_entry)
			{
				first_root_entry = &entry;
			}
			if (is_real_directory(root / entry.source) && find_main_lua(root / entry.source).empty())
			{
				continue;
			}
			if (!find_main_lua(root / entry.source).empty())
			{
				target = entry.target;
				return root / entry.source;
			}
		}
		// Rule 3: the first "./" entry, even without main.lua. The caller logs the missing main.lua.
		if (first_root_entry)
		{
			target = first_root_entry->target;
			return root / first_root_entry->source;
		}
		return {};
	}

	std::filesystem::path find_data_dir(const std::filesystem::path& root, const std::vector<copy_entry>& entries)
	{
		for (const auto& entry : entries)
		{
			if (is_target(entry.target, k_data_target))
			{
				return root / entry.source;
			}
		}
		return {};
	}

	std::vector<std::filesystem::path> find_lovely_dirs(const std::filesystem::path& scripts_dir,
	                                                    const std::filesystem::path& root,
	                                                    const std::vector<copy_entry>& entries,
	                                                    std::string& warning)
	{
		warning.clear();
		std::vector<std::filesystem::path> dirs;
		// Location 1: <scripts folder>/lovely or <scripts folder>/lovely.toml. lovely-lib reads both from the folder
		// it gets, so a mod with only a lovely.toml file also loads its patches (the review fix). The name rule
		// still needs the "lovely" folder for the lovely/*.toml patches.
		if (!scripts_dir.empty())
		{
			const auto folder = scripts_dir / "lovely";
			const auto toml   = scripts_dir / "lovely.toml";
			if (is_real_directory(folder) || is_real_file(toml))
			{
				dirs.push_back(scripts_dir);
			}
		}
		// Location 2: the source folder of a [[build.copy]] entry with target "./lovely".
		for (const auto& entry : entries)
		{
			if (!is_target(entry.target, k_lovely_target))
			{
				continue;
			}
			const auto folder = root / entry.source;
			if (!is_real_directory(folder))
			{
				continue;
			}
			if (folder.filename() != "lovely")
			{
				// The accepted limit (#108): lovely-lib takes only folders named "lovely".
				warning = "the ./lovely source folder \"" + to_utf8(folder) + "\" is not named \"lovely\"; the mod loads without its lovely patches";
				continue;
			}
			dirs.push_back(folder.parent_path());
		}
		return dirs;
	}

	// ---- The scan ----

	namespace
	{
		// Collects the scan state: the exclude list, the IDs seen in this scan, and the result.
		struct scan_context
		{
			const std::vector<std::filesystem::path>* excludes;
			std::vector<std::string> seen_guids;
			std::vector<local_mod>* result;
		}
		;

		// Takes one project folder (the folder of a thunderstore.toml), or logs why it is skipped.
		void take_project_folder(const std::filesystem::path& root, scan_context& ctx)
		{
			local_mod mod;
			std::string problem;
			if (!parse_thunderstore_toml(root / "thunderstore.toml", mod, problem))
			{
				LOGF(WARNING, "Local mod not loaded ({}): {}", to_utf8(root), problem);
				return;
			}

			// One project per mod ID. The first one wins. seen_guids holds only the IDs this scan already took, so a
			// second project folder that repeats a mod ID is skipped. An installed mod with the same ID is not skipped
			// here: the loader's replace rule (#107) lets the local mod win.
			if (std::find(ctx.seen_guids.begin(), ctx.seen_guids.end(), mod.guid) != ctx.seen_guids.end())
			{
				LOGF(WARNING, "Local mod not loaded ({}): the mod ID {} is already loaded", to_utf8(root), mod.guid);
				return;
			}

			std::string target;
			mod.scripts_dir = find_scripts_dir(root, mod.copy_entries, target);
			if (mod.scripts_dir.empty())
			{
				LOGF(WARNING, "Local mod not loaded ({}): no [[build.copy]] entry gives a scripts folder", to_utf8(root));
				return;
			}
			if (find_main_lua(mod.scripts_dir).empty())
			{
				LOGF(WARNING, "Local mod not loaded ({}): the scripts folder ({}) has no main.lua", to_utf8(root), to_utf8(mod.scripts_dir));
				return;
			}

			mod.data_dir = find_data_dir(root, mod.copy_entries);

			std::string warning;
			mod.lovely_dirs = find_lovely_dirs(mod.scripts_dir, root, mod.copy_entries, warning);
			if (!warning.empty())
			{
				LOGF(WARNING, "Local mod {} ({}): {}", mod.guid, to_utf8(root), warning);
			}

			// The module_info the loader uses: the in-memory manifest, the scripts folder, and the guid.
			mod.module_info.m_path        = find_main_lua(mod.scripts_dir);
			mod.module_info.m_folder_path = mod.scripts_dir;
			mod.module_info.m_data_folder_path =
			    mod.data_dir; // Hell2Pomegranate: dev mode (#107), the _PLUGIN data paths (empty when there is no data entry)
			// Hell2Pomegranate: dev mode overlay (#111). The project folder and the lovely patch folders, for the Mod
			// Info window and the dev mode menu. The project root is also the local-mod flag (is_local_mod).
			mod.module_info.m_project_root = mod.root;
			mod.module_info.m_lovely_dirs  = mod.lovely_dirs;

			ctx.seen_guids.push_back(mod.guid);
			ctx.result->push_back(std::move(mod));
		}

		// Walks one folder for thunderstore.toml files. Does not follow links (the CLAUDE.md rule), skips the
		// excluded folders, and stops at a project folder: a thunderstore.toml inside one is not a second mod.
		void scan_folder(const std::filesystem::path& folder, scan_context& ctx)
		{
			if (is_excluded(folder, *ctx.excludes))
			{
				return;
			}

			std::error_code ec;
			const auto toml_path = folder / "thunderstore.toml";
			// A link does not count (the CLAUDE.md rule, the review fix): the folder is a project only when the toml
			// file is a real file, and the parser never reads through a link.
			const auto toml_status = std::filesystem::symlink_status(toml_path, ec);
			if (!ec && toml_status.type() == std::filesystem::file_type::regular)
			{
				take_project_folder(folder, ctx);
				return;
			}

			// No skip_permission_denied (#113): a folder that the scan cannot read gets a log line, so the author can
			// see why a project did not load. The scan skips that folder and continues with the other folders.
			std::vector<std::filesystem::path> subfolders;
			for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
			{
				// The error_code form, so a bad entry cannot throw during the start (#113).
				std::error_code entry_ec;
				const auto status = it->symlink_status(entry_ec);
				if (entry_ec || status.type() != std::filesystem::file_type::directory)
				{
					continue; // links and everything else are skipped; the scan never follows them
				}
				subfolders.push_back(it->path());
			}
			if (ec)
			{
				LOGF(WARNING, "Local mod search skipped a folder that it cannot read: {} ({})", to_utf8(folder), ec.message());
				return;
			}
			std::sort(subfolders.begin(), subfolders.end()); // a stable order, so the log and the first-wins rule hold
			for (const auto& sub : subfolders)
			{
				scan_folder(sub, ctx);
			}
		}
	} // namespace

	std::vector<local_mod> scan_local_mods(const std::vector<std::filesystem::path>& from_paths,
	                                       const std::vector<std::filesystem::path>& exclude_paths)
	{
		std::vector<local_mod> result;
		scan_context ctx{&exclude_paths, {}, &result};

		for (const auto& from : from_paths)
		{
			const auto expanded = expand_home(from);
			if (expanded.empty() || !expanded.is_absolute())
			{
				LOGF(WARNING, "Local mod search path skipped, it is not absolute after home expansion: {}", to_utf8(from));
				continue;
			}
			if (is_excluded(expanded, exclude_paths))
			{
				continue;
			}

			std::error_code ec;
			const auto status = std::filesystem::symlink_status(expanded, ec);
			if (ec || status.type() != std::filesystem::file_type::directory)
			{
				LOGF(WARNING, "Local mod search path skipped, it is not a folder: {}", to_utf8(from));
				continue;
			}

			scan_folder(expanded, ctx);
		}

		// The load order rule: sorted by mod ID.
		std::sort(result.begin(), result.end(), [](const local_mod& a, const local_mod& b) { return a.guid < b.guid; });
		return result;
	}

	// ---- Hot reload watching ----

	namespace
	{
		// True for the files whose change rebuilds the lovely patch table (#108): lovely.toml, any *.toml inside a
		// folder named "lovely", and .lovelyignore. These are the files lovely-lib scans, so a change to one of them
		// means the patch table may be stale.
		bool is_lovely_file(const std::filesystem::path& path)
		{
			const auto name = path.filename().string();
			if (name == "lovely.toml" || name == ".lovelyignore")
			{
				return true;
			}
			return path.extension() == ".toml" && path.parent_path().filename() == "lovely";
		}

		bool is_lua_file(const std::filesystem::path& path)
		{
			return path.extension() == ".lua";
		}
	} // namespace

	std::string lowercase_ascii(const std::string& name)
	{
		std::string result;
		result.reserve(name.size());
		for (const char c : name)
		{
			// ASCII only, so UTF-8 names keep their bytes (the ASCII case-insensitive rule of #108).
			result.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c);
		}
		return result;
	}

	bool is_valid_mod_guid(const std::string& name)
	{
		// The installed-mod rule (lua_manager.cpp get_module_info): the folder name is AuthorName-ModName, so exactly
		// one '-' and no empty part.
		const auto pos = name.find('-');
		if (pos == std::string::npos)
		{
			return false; // no '-'
		}
		if (name.find('-', pos + 1) != std::string::npos)
		{
			return false; // more than one '-'
		}
		return pos > 0 && pos + 1 < name.size(); // both parts are non-empty
	}

	std::vector<std::string> replaced_installed_guids(const std::vector<std::string>& installed_guids,
	                                                   const std::vector<local_mod>& local_mods)
	{
		std::vector<std::string> replaced;
		for (const auto& guid : installed_guids)
		{
			for (const auto& local : local_mods)
			{
				if (local.guid == guid)
				{
					replaced.push_back(guid);
					break;
				}
			}
		}
		return replaced;
	}

	std::vector<std::string> merge_local_mods_into_module_map(std::map<std::string, big::module_info>& module_map,
	                                                          const std::vector<local_mod>& local_mods)
	{
		// The replaced IDs follow the installed order, like replaced_installed_guids returns them.
		std::vector<std::string> installed_guids;
		installed_guids.reserve(module_map.size());
		for (const auto& [guid, info] : module_map)
		{
			installed_guids.push_back(guid);
		}
		auto replaced = replaced_installed_guids(installed_guids, local_mods);

		for (const auto& local_mod : local_mods)
		{
			// Hell2Pomegranate: dev mode overlay (#111). A copy, so the merge can record the replaced installed
			// version before the local mod takes the map slot.
			auto info = local_mod.module_info;
			if (const auto installed = module_map.find(info.m_guid); installed != module_map.end())
			{
				info.m_replaced_version = installed->second.m_manifest.version_number; // the replace rule: the local mod wins
				installed->second       = info;
			}
			else
			{
				module_map.insert({info.m_guid, info});
			}
		}
		return replaced;
	}

	bool is_local_mod(const big::module_info& info)
	{
		// Hell2Pomegranate: dev mode overlay (#111). The project root is set only for a local mod project folder.
		return !info.m_project_root.empty();
	}

	std::string mod_menu_label(const std::string& guid, bool is_local)
	{
		// Hell2Pomegranate: dev mode overlay (#111). The tag marks a mod that came from a local project folder.
		return is_local ? guid + " [local]" : guid;
	}

	std::string crash_mod_line(const std::string& guid, const std::string& version, size_t error_count, bool is_local)
	{
		// Hell2Pomegranate: dev mode overlay (#111). One line of the crash report mod list. No project paths:
		// a crash report can be shared with other people.
		std::string line = guid + " " + version;
		if (is_local)
		{
			line += " [local]";
		}
		if (error_count)
		{
			line += std::format(" ({} errors)", error_count);
		}
		return line;
	}

	std::vector<std::string> replaced_installed_folder_names(const std::filesystem::path& plugins_path,
	                                                         const std::vector<local_mod>& local_mods)
	{
		std::vector<std::string> skip_names;
		if (local_mods.empty())
		{
			return skip_names;
		}

		// The match rule (#108): ASCII case-insensitive, like the skip names inside lovely-lib. The local mod IDs
		// come from thunderstore.toml and keep their case, so lowercase them here. The review fix: the old code kept
		// the original case and matched it against the lowercase folder name, so the skip list stayed empty for
		// every ID with a capital letter.
		std::set<std::string> replaced_lower;
		for (const auto& mod : local_mods)
		{
			replaced_lower.insert(lowercase_ascii(mod.guid));
		}

		// The review fix: never throw when the plugins folder cannot be read. The error_code overloads turn a bad
		// folder into an empty list, so the start continues without the skip list.
		std::error_code ec;
		if (!std::filesystem::is_directory(plugins_path, ec) || ec)
		{
			return skip_names;
		}

		for (std::filesystem::directory_iterator it(plugins_path, std::filesystem::directory_options::skip_permission_denied, ec), end;
		     !ec && it != end; it.increment(ec))
		{
			if (ec)
			{
				break;
			}
			// is_directory follows links, like the installed-mod scan in the loader (lua_manager.hpp), so a linked
			// installed mod is skipped too.
			std::error_code dir_ec;
			if (!std::filesystem::is_directory(it->path(), dir_ec) || dir_ec)
			{
				continue;
			}
			const std::string name = to_utf8(it->path().filename());
			if (replaced_lower.contains(lowercase_ascii(name)))
			{
				skip_names.push_back(name);
			}
		}

		std::sort(skip_names.begin(), skip_names.end()); // a stable order, so the log and the tests are deterministic
		return skip_names;
	}

	// ---- The dev data folder (#109) ----

	std::filesystem::path dev_data_folder(const std::filesystem::path& dev_data_root, const std::string& guid)
	{
		return dev_data_root / guid;
	}

	namespace
	{
		// Copies one real file into the staging folder. First it tries an APFS clone (#122): the clone is almost
		// instant and shares disk blocks with the source until one of them changes. CLONE_NOFOLLOW: a link is
		// never followed. If the clone fails (for example, another volume, or a disk that is not APFS), the
		// normal copy runs. Returns false, with problem naming the cause, when the copy fails.
		bool copy_one_file(const std::filesystem::path& from,
		                   const std::filesystem::path& to,
		                   bool allow_clone,
		                   dev_data_copy_stats& stats,
		                   std::string& problem)
		{
			if (allow_clone && clonefile(from.c_str(), to.c_str(), CLONE_NOFOLLOW | CLONE_NOOWNERCOPY) == 0)
			{
				++stats.cloned;
				return true;
			}
			std::error_code ec;
			std::filesystem::copy_file(from, to, std::filesystem::copy_options::none, ec);
			if (ec)
			{
				problem = "cannot copy " + to_utf8(from) + ": " + ec.message();
				return false;
			}
			++stats.copied;
			return true;
		}

		// Copies a real folder and everything under it. Never follows links: an entry that is a link or another
		// kind is skipped. Returns false, with problem naming the cause, when a read or a copy fails. The loader
		// deletes nothing (#109 and the file safety rules), so a failed copy leaves the staging folder in place.
		bool copy_tree(const std::filesystem::path& from,
		               const std::filesystem::path& to,
		               bool allow_clone,
		               dev_data_copy_stats& stats,
		               std::string& problem)
		{
			std::error_code ec;
			std::filesystem::create_directories(to, ec);
			if (ec)
			{
				problem = "cannot make " + to_utf8(to) + ": " + ec.message();
				return false;
			}

			for (std::filesystem::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec))
			{
				std::error_code status_ec;
				const auto status = it->symlink_status(status_ec);
				if (status_ec)
				{
					problem = "cannot read " + to_utf8(from) + ": " + status_ec.message();
					return false;
				}
				if (status.type() == std::filesystem::file_type::directory)
				{
					if (!copy_tree(it->path(), to / it->path().filename(), allow_clone, stats, problem))
					{
						return false;
					}
				}
				else if (status.type() == std::filesystem::file_type::regular)
				{
					if (!copy_one_file(it->path(), to / it->path().filename(), allow_clone, stats, problem))
					{
						return false;
					}
				}
				// A link or another kind of entry is skipped: the copy never follows it (#109).
			}
			if (ec)
			{
				problem = "cannot read " + to_utf8(from) + ": " + ec.message();
				return false;
			}
			return true;
		}
	} // namespace

	data_tree_size measure_data_tree(const std::filesystem::path& folder)
	{
		data_tree_size size;
		std::error_code ec;
		// No recursion into links: recursive_directory_iterator does not follow directory links by default.
		for (std::filesystem::recursive_directory_iterator it(folder, std::filesystem::directory_options::skip_permission_denied, ec), end;
		     !ec && it != end; it.increment(ec))
		{
			std::error_code status_ec;
			const auto status = it->symlink_status(status_ec);
			if (status_ec || status.type() != std::filesystem::file_type::regular)
			{
				continue; // the copy skips links and other kinds too
			}
			std::error_code size_ec;
			const auto bytes = it->file_size(size_ec);
			++size.files;
			if (!size_ec)
			{
				size.bytes += bytes;
			}
		}
		return size;
	}

	std::string format_data_size(std::uintmax_t bytes)
	{
		constexpr const char* units[] = {"bytes", "KB", "MB", "GB", "TB"};
		if (bytes < 1024)
		{
			return std::format("{} bytes", bytes);
		}
		double value = static_cast<double>(bytes);
		size_t unit  = 0;
		while (value >= 1024.0 && unit + 1 < std::size(units))
		{
			value /= 1024.0;
			++unit;
		}
		return std::format("{:.1f} {}", value, units[unit]);
	}

	dev_data_result ensure_dev_data_folder(const std::filesystem::path& installed_data_folder,
	                                       const std::filesystem::path& dev_data_root,
	                                       const std::string& guid,
	                                       std::string& problem,
	                                       bool allow_clone)
	{
		problem.clear();
		const auto dest = dev_data_folder(dev_data_root, guid);

		// The destination rule (#109): the copy runs only when the dev data folder is not there. An existing copy
		// is the mod's persistent writable state, so it is never overwritten or refreshed. Apple's libc++ sets
		// ec to ENOENT for a missing path, so a not_found type is the free spot even when ec is set (the same
		// rule as file_manager::ensure_folder_exists).
		std::error_code ec;
		const auto dest_status = std::filesystem::symlink_status(dest, ec);
		if (dest_status.type() == std::filesystem::file_type::directory)
		{
			return dev_data_result::already_exists;
		}
		if (dest_status.type() != std::filesystem::file_type::not_found)
		{
			if (ec || dest_status.type() == std::filesystem::file_type::none)
			{
				problem = "cannot check the dev data folder " + to_utf8(dest) + ": " + ec.message();
				return dev_data_result::failed;
			}
			// A file or a link is in the way. The loader deletes nothing, so the dev decides what happens.
			problem = "a file or a link is in the way of the dev data folder: " + to_utf8(dest);
			return dev_data_result::failed;
		}
		// The destination is free. The code below fills it with a copy or an empty folder.

		// The source rule (#109): the installed data folder must be a real folder. A missing folder, a file, or a
		// link gives an empty dev data folder instead of a copy, so the mod data paths stay the same on each
		// start (review fix). A mod that had no installed data is not a problem, so problem stays empty for
		// no_installed_data.
		if (!is_real_directory(installed_data_folder))
		{
			std::error_code make_ec;
			std::filesystem::create_directories(dest, make_ec);
			if (make_ec)
			{
				problem = "cannot make the empty dev data folder " + to_utf8(dest) + ": " + make_ec.message();
				return dev_data_result::failed;
			}
			return dev_data_result::no_installed_data;
		}

		// The staging rule (#109): the copy runs in its own folder and moves into place when it is complete, so a
		// crash leaves no half copy at the destination. The loader deletes nothing, so a staging folder from a
		// failed copy stays, and the dev removes it by hand.
		const auto staging = dev_data_root / (".copying-" + guid);
		std::error_code staging_ec;
		const auto staging_status = std::filesystem::symlink_status(staging, staging_ec);
		if (staging_status.type() != std::filesystem::file_type::not_found)
		{
			if (staging_ec || staging_status.type() == std::filesystem::file_type::none)
			{
				problem = "cannot check the copy folder " + to_utf8(staging) + ": " + staging_ec.message();
			}
			else
			{
				problem = "an unfinished copy is in the way: " + to_utf8(staging)
				          + ". Delete that folder, then start the game again.";
			}
			return dev_data_result::failed;
		}

		// The start log (#122): a large mod can copy gigabytes before the game window opens. Without this line the
		// game can look frozen.
		const auto size = measure_data_tree(installed_data_folder);
		LOGF(INFO,
		     "Dev mode: copying {} files ({}) for {}. This can take some time.",
		     size.files,
		     format_data_size(size.bytes),
		     guid);
		const auto started = std::chrono::steady_clock::now();
		dev_data_copy_stats stats;
		if (!copy_tree(installed_data_folder, staging, allow_clone, stats, problem))
		{
			return dev_data_result::failed;
		}
		const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
		LOGF(INFO,
		     "Dev mode: copied {} files for {} in {:.1f} s ({} clones, {} full copies).",
		     stats.cloned + stats.copied,
		     guid,
		     seconds,
		     stats.cloned,
		     stats.copied);

		// rename can replace an empty destination folder that another program makes after the check above.
		// The risk is small and the loader deletes nothing (review fix).
		std::error_code move_ec;
		std::filesystem::rename(staging, dest, move_ec);
		if (move_ec)
		{
			problem = "cannot move the copy into place: " + move_ec.message() + ". Delete " + to_utf8(staging)
			          + ", then start the game again.";
			return dev_data_result::failed;
		}
		return dev_data_result::copied;
	}

	std::vector<std::string> stale_dev_data_ids(const std::filesystem::path& dev_data_root,
	                                            const std::vector<local_mod>& local_mods)
	{
		std::vector<std::string> stale;
		std::error_code ec;
		if (!std::filesystem::is_directory(dev_data_root, ec))
		{
			return stale; // a missing or unreadable root has nothing to warn about; the call never throws
		}

		std::set<std::string> known;
		for (const auto& mod : local_mods)
		{
			known.insert(mod.guid);
		}

		for (std::filesystem::directory_iterator it(dev_data_root, ec), end; !ec && it != end; it.increment(ec))
		{
			std::error_code status_ec;
			const auto status = it->symlink_status(status_ec);
			if (status_ec)
			{
				continue; // an entry that cannot be checked is skipped, the warning list is best effort
			}
			// Only real folders directly under the root count. The loader never follows links (#109).
			if (status.type() != std::filesystem::file_type::directory)
			{
				continue;
			}
			const std::string name = to_utf8(it->path().filename());
			if (name.starts_with('.'))
			{
				continue; // the loader's own staging names are not mod IDs
			}
			if (!known.contains(name))
			{
				stale.push_back(name);
			}
		}

		std::sort(stale.begin(), stale.end()); // a stable order, so the log and the tests are deterministic
		return stale;
	}

	// ---- The data folders of the session (#117) ----

	std::filesystem::path clean_data_folder(const std::filesystem::path& folder)
	{
		if (folder.empty())
		{
			return folder;
		}
		auto result = folder.lexically_normal();
		// lexically_normal keeps a trailing separator ("a/b/"), which gives an empty file name.
		if (!result.has_filename() && result.has_parent_path() && result != result.root_path())
		{
			result = result.parent_path();
		}
		return result;
	}

	std::set<std::string> installed_mod_folder_names(const std::filesystem::path& plugins_path)
	{
		std::set<std::string> names;
		std::error_code ec;
		if (!std::filesystem::is_directory(plugins_path, ec) || ec)
		{
			return names;
		}
		for (std::filesystem::directory_iterator it(plugins_path, std::filesystem::directory_options::skip_permission_denied, ec), end;
		     !ec && it != end; it.increment(ec))
		{
			std::error_code dir_ec;
			if (std::filesystem::is_directory(it->path(), dir_ec) && !dir_ec)
			{
				names.insert(to_utf8(it->path().filename()));
			}
		}
		return names;
	}

	std::vector<data_folder_choice> choose_data_folders(const std::vector<local_mod>& local_mods,
	                                                    const std::set<std::string>& installed_guids,
	                                                    const std::filesystem::path& plugins_data_path,
	                                                    const std::filesystem::path& dev_data_root)
	{
		std::vector<data_folder_choice> choices;
		choices.reserve(local_mods.size());
		for (const auto& mod : local_mods)
		{
			data_folder_choice choice{.guid = mod.guid};
			// The replace rule matches the loader merge (merge_local_mods_into_module_map): the same mod ID.
			const bool replaces = installed_guids.contains(mod.guid);

			if (!mod.data_dir.empty())
			{
				// The project data entry wins (#109 review fix).
				choice.folder = clean_data_folder(mod.data_dir);
				if (replaces)
				{
					LOGF(INFO, "Dev mode: the local mod {} keeps its project data folder {}.", mod.guid, to_utf8(choice.folder));
				}
			}
			else if (replaces)
			{
				const auto installed_data = plugins_data_path / mod.guid;
				if (dev_data_root.empty())
				{
					LOGF(WARNING,
					     "Dev mode: the local mod {} has no dev data folder. The mod writes into the installed mod data folder {}.",
					     mod.guid,
					     to_utf8(installed_data));
				}
				else
				{
					const auto dev_folder = dev_data_folder(dev_data_root, mod.guid);
					std::string problem;
					switch (ensure_dev_data_folder(installed_data, dev_data_root, mod.guid, problem))
					{
					case dev_data_result::copied:
						LOGF(INFO, "Dev mode: the local mod {} reads and writes its data in {}.", mod.guid, to_utf8(dev_folder));
						choice.folder = clean_data_folder(dev_folder);
						break;
					case dev_data_result::already_exists:
						LOGF(INFO, "Dev mode: the local mod {} keeps its dev data folder {}.", mod.guid, to_utf8(dev_folder));
						choice.folder = clean_data_folder(dev_folder);
						break;
					case dev_data_result::no_installed_data:
						LOGF(INFO,
						     "Dev mode: the local mod {} had no installed data folder, so it gets an empty dev data folder {}.",
						     mod.guid,
						     to_utf8(dev_folder));
						choice.folder = clean_data_folder(dev_folder);
						break;
					case dev_data_result::failed:
						LOGF(WARNING,
						     "Dev mode: the dev data folder of {} is not ready: {} The mod writes into the installed mod data folder {}.",
						     mod.guid,
						     problem,
						     to_utf8(installed_data));
						break; // the default path, plugins_data/<guid>
					}
				}
			}
			// A new local mod with no data entry keeps the default path.
			choices.push_back(std::move(choice));
		}
		return choices;
	}

	data_scan_plan make_data_scan_plan(const std::vector<data_folder_choice>& choices)
	{
		data_scan_plan plan;
		for (const auto& choice : choices)
		{
			if (choice.folder.empty())
			{
				continue; // the default path is in plugins_data, so the usual scan reads it
			}
			plan.skip_names.insert(choice.guid);
			if (std::find(plan.local_roots.begin(), plan.local_roots.end(), choice.folder) == plan.local_roots.end())
			{
				plan.local_roots.push_back(choice.folder);
			}
		}
		return plan;
	}

	bool path_in_folder(std::string_view path, std::string_view folder)
	{
		while (folder.size() > 1 && folder.back() == '/')
		{
			folder.remove_suffix(1); // "/a/Mod/" is the same folder as "/a/Mod"
		}
		if (folder.empty() || !path.starts_with(folder))
		{
			return false;
		}
		return path.size() == folder.size() || path[folder.size()] == '/' || folder == "/";
	}

	// ---- The session scan ----

	namespace
	{
		// The scan result of this game session. The lovely init (hades2/lovely.cpp) and the loader (lua_manager.cpp
		// load_local_mods) share it, and the hot reload rebuild reuses it. Game thread only: all three callers run on
		// the game thread, so no lock is needed. The review fix: the rebuild used to scan the search folders again
		// on the game thread, which could stop the game for a short time with a wide search folder.
		std::vector<local_mod> g_session_local_mods;
		bool                   g_session_scanned = false;
	} // namespace

	const std::vector<local_mod>& session_local_mods(const std::vector<std::filesystem::path>& from_paths,
	                                                 const std::vector<std::filesystem::path>& exclude_paths)
	{
		if (!g_session_scanned)
		{
			g_session_local_mods = scan_local_mods(from_paths, exclude_paths);
			g_session_scanned    = true;
		}
		return g_session_local_mods;
	}

	void reset_session_local_mods()
	{
		g_session_local_mods.clear();
		g_session_scanned = false;
	}

	mod_watch_targets watch_targets_for_mod(const std::filesystem::path& scripts_dir,
	                                        const std::vector<std::filesystem::path>& lovely_dirs)
	{
		mod_watch_targets targets;
		if (!scripts_dir.empty())
		{
			targets.folders.push_back(scripts_dir);
		}

		// The patch paths are always in the list, also when they do not exist now. The snapshot treats a missing
		// path or a link as empty, so a delete or a new file is a change, and the watch never follows a link.
		const auto add_once = [&targets](const std::filesystem::path& path)
		{
			if (std::find(targets.patch_paths.begin(), targets.patch_paths.end(), path) == targets.patch_paths.end())
			{
				targets.patch_paths.push_back(path);
			}
		};

		for (const auto& dir : lovely_dirs)
		{
			if (dir == scripts_dir)
			{
				continue; // the location 1 rule: the watch of the scripts folder already covers it
			}
			add_once(dir / "lovely");
			add_once(dir / "lovely.toml");
		}
		return targets;
	}

	local_mod_watch snapshot_local_mod_watch(const mod_watch_targets& targets)
	{
		return snapshot_local_mod_watch(targets.folders, targets.patch_paths);
	}

	local_mod_watch snapshot_local_mod_watch(const std::vector<std::filesystem::path>& folders,
	                                         const std::vector<std::filesystem::path>& patch_paths)
	{
		local_mod_watch watch;
		std::vector<std::filesystem::path> stack(folders.begin(), folders.end());

		// The optional patch paths. A missing path is empty, not a problem: the author can delete a patch file or
		// add one later. A link or another kind of entry is skipped, because the watch never follows links.
		for (const auto& path : patch_paths)
		{
			std::error_code ec;
			const auto status = std::filesystem::symlink_status(path, ec);
			if (status.type() == std::filesystem::file_type::not_found)
			{
				continue;
			}
			if (ec)
			{
				watch.problem = "cannot read the watched path: " + path.string();
				return watch;
			}
			if (status.type() == std::filesystem::file_type::directory)
			{
				stack.push_back(path);
			}
			else if (status.type() == std::filesystem::file_type::regular)
			{
				std::error_code tec;
				const auto written = std::filesystem::last_write_time(path, tec);
				if (!tec)
				{
					watch.files.push_back(watched_path{path, path.filename().string(), written});
				}
			}
		}

		while (!stack.empty())
		{
			const auto folder = stack.back();
			stack.pop_back();

			std::error_code ec;
			const auto folder_status = std::filesystem::symlink_status(folder, ec);
			if (ec || folder_status.type() != std::filesystem::file_type::directory)
			{
				watch.problem = "cannot read the watched folder: " + folder.string();
				return watch;
			}

			// No skip_permission_denied here: a folder the watcher cannot read is a watch problem, not an empty
			// folder. Skipping the error would make the next snapshot look empty and the watcher would queue a
			// reload of a mod it never really read.
			std::vector<std::filesystem::path> subfolders;
			for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
			{
				const auto entry_status = it->symlink_status(ec);
				if (ec)
				{
					break;
				}
				switch (entry_status.type())
				{
				case std::filesystem::file_type::directory:
					subfolders.push_back(it->path());
					break;
				case std::filesystem::file_type::regular:
				{
					std::error_code tec;
					const auto written = std::filesystem::last_write_time(it->path(), tec);
					if (tec)
					{
						continue; // the write time cannot be read; skip this file
					}
					watch.files.push_back(watched_path{it->path(), it->path().filename().string(), written});
					break;
				}
				default:
					break; // links and everything else are skipped; the watch never follows them
				}
			}
			if (ec)
			{
				watch.problem = "cannot read the watched folder: " + folder.string();
				return watch;
			}

			std::sort(subfolders.begin(), subfolders.end()); // a stable order, so the snapshot is deterministic
			for (const auto& sub : subfolders)
			{
				stack.push_back(sub);
			}
		}
		return watch;
	}

	namespace
	{
		std::atomic<unsigned long long> g_watcher_generation{0};
	} // namespace

	unsigned long long start_watcher_generation()
	{
		return ++g_watcher_generation;
	}

	bool is_current_watcher_generation(unsigned long long generation)
	{
		return g_watcher_generation.load() == generation;
	}

	bool compare_local_mod_watch(const local_mod_watch& before,
	                             const local_mod_watch& after,
	                             bool& lua_changed,
	                             bool& lovely_changed,
	                             std::vector<std::string>& changed_names)
	{
		lua_changed    = false;
		lovely_changed = false;
		changed_names.clear();

		if (!before.problem.empty() || !after.problem.empty())
		{
			return false; // the folder state cannot be read; the caller reads problem from the snapshot
		}

		std::map<std::filesystem::path, std::filesystem::file_time_type> before_map;
		for (const auto& file : before.files)
		{
			before_map.emplace(file.path, file.written);
		}
		std::map<std::filesystem::path, std::filesystem::file_time_type> after_map;
		for (const auto& file : after.files)
		{
			after_map.emplace(file.path, file.written);
		}

		std::set<std::filesystem::path> all_paths;
		for (const auto& entry : before_map)
		{
			all_paths.insert(entry.first);
		}
		for (const auto& entry : after_map)
		{
			all_paths.insert(entry.first);
		}

		std::set<std::string> seen_names;
		for (const auto& path : all_paths)
		{
			const auto it_before = before_map.find(path);
			const auto it_after  = after_map.find(path);

			bool changed = false;
			if (it_before == before_map.end() || it_after == after_map.end())
			{
				changed = true; // added or removed
			}
			else if (it_before->second != it_after->second)
			{
				changed = true; // modified
			}
			if (!changed)
			{
				continue;
			}

			if (is_lua_file(path))
			{
				lua_changed = true;
			}
			if (is_lovely_file(path))
			{
				lovely_changed = true;
			}
			const auto name = path.filename().string();
			if (seen_names.insert(name).second)
			{
				changed_names.push_back(name);
			}
		}
		return true;
	}
} // namespace h2_local_mods
