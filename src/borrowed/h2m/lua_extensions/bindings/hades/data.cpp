// h2macos: borrowed in part from Hell2Modding src/lua_extensions/bindings/hades/data.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Divergences are marked "h2macos:".
//
// h2macos: only on_sjson_read_as_string and SJSON_DATA_DIR_NAME are ported so far (first slice, #16). Their
// callbacks are recorded exactly as upstream does, but nothing fires them yet: upstream calls them from its game
// file-stream hooks (CreateStream / PlatformOpenFile / fsAppendPathComponent / FileStreamRead), and on Mac those
// become one hook on FileStreamOpen (#4), which isn't ported yet. Every other rom.data function raises a
// "not yet supported on macOS" error naming itself.
#include "data.hpp"

#include "sjson_overlay.hpp"

#include <lua/lua_manager.hpp>
#include <lua_extensions/lua_manager_extension.hpp>
#include <lua_extensions/lua_module_ext.hpp>
#include <mutex>

namespace lua::hades::data
{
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
