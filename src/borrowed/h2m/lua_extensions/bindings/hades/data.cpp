// h2macos: borrowed in part from Hell2Modding src/lua_extensions/bindings/hades/data.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Divergences are marked "h2macos:".
//
// h2macos: ported so far: on_sjson_read_as_string with the game file-stream hooks that fire it, and
// SJSON_DATA_DIR_NAME. On Mac, Windows' CreateStream / CreateStreamWithRetry / PlatformOpenFile hooks become one
// hook on FileStreamOpen, The Forge's PlatformOpenFile with an extra leading IFileSystem* (research:
// mac-symbol-map.md, file redirection). Every other rom.data function raises a "not yet supported on macOS" error.
#include "data.hpp"

#include "sjson_overlay.hpp"

#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>
#include <lua/lua_manager.hpp>
#include <string/string.hpp>
#include <lua_extensions/lua_manager_extension.hpp>
#include <lua_extensions/lua_module_ext.hpp>
#include <mutex>

namespace lua::hades::data
{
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

	// h2macos: thread_local instead of a global guarded by the manager mutex: the texture streamer thread also calls
	// fsAppendPathComponent (research: mac-symbol-map.md), so the stream being opened is per thread.
	static thread_local void* g_current_file_stream = nullptr;

	static constexpr size_t g_GetFileSize_index = 7; // gSystemFileIO slot 7 on Mac too (mac-symbol-map.md)

	// h2macos: stands in for upstream's hook_sgg_PlatformFile_CreateStream(WithRetry) (which set g_current_file_stream
	// around the open) and hook_PlatformOpenFile (which patched GetFileSize after a successful open). On Mac both
	// CreateStream variants are inlined and every open goes through FileStreamOpen(IFileSystem*, ResourceDirectory,
	// const char*, FileMode, FileStream*).
	static bool hook_FileStreamOpen(void* io, int32_t resourceDir, const char* fileName, int32_t mode, void* file_stream)
	{
		// h2macos: forget any SJSON path recorded for an earlier stream at this address. Upstream never erases entries,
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
					char original_path[512];
					strncpy(original_path, basePath, sizeof(original_path) - 1);
					original_path[sizeof(original_path) - 1] = '\0';
					size_t base_len = strlen(original_path);
					if (base_len > 0 && original_path[base_len - 1] != '\\' && original_path[base_len - 1] != '/')
					{
						strncat(original_path, "\\", sizeof(original_path) - base_len - 1);
					}
					strncat(original_path, pathComponent, sizeof(original_path) - strlen(original_path) - 1);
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
									// h2macos: no MessageBoxA/TerminateProcess; the error is logged and flushed above, then abort.
									std::abort();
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

	void bind(sol::state_view& state, sol::table& lua_ext)
	{
		// h2macos: the file-stream hooks behind on_sjson_read_as_string (upstream data.cpp:497-522, Mac symbols).
		{
			static auto hook_open = big::hooking::detour_hook_helper::add<hook_FileStreamOpen>("hook_FileStreamOpen", big::hades2_symbol_to_address["FileStreamOpen"]);
			static auto hook_read = big::hooking::detour_hook_helper::add<hook_FileStreamRead>("hook_FileStreamRead", big::hades2_symbol_to_address["FileStreamRead"]);
			static auto hook_append = big::hooking::detour_hook_helper::add<hook_fsAppendPathComponent>("hook_fsAppendPathComponent", big::hades2_symbol_to_address["fsAppendPathComponent"]);
		}

		auto ns = lua_ext.create_named("data");
		ns.set_function("on_sjson_read_as_string", sol::overload(on_sjson_read_as_string_no_path_filter, on_sjson_read_as_string_with_path_filter));

		ns["SJSON_DATA_DIR_NAME"] = sjson_overlay::SJSON_DATA_DIR_NAME;

		// h2macos: the rest of rom.data (including the draw_* functions from draw.cpp) is not ported yet.
		for (const char* fn : {"reload_game_data", "get_string_from_hash_guid", "get_hash_guid_from_string", "load_package_overrides_get", "load_package_overrides_set", "add_granny_file", "add_package_file", "register_sjson_file", "register_content_directory", "register_file_redirect", "register_plugin_file", "draw_set_visible", "draw_dump_pool_stats", "draw_populate_entry_textures", "draw_set_mesh_visible", "draw_swap_to_variant", "draw_restore_stock"})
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
