// Hell2Pomegranate: borrowed in part from Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE): the lovely
// injector integration (main.cpp:1193-1236, 2927-2928, 3485-3486). Divergences are marked "Hell2Pomegranate:".
#include "hades2/hades_lua.hpp"

#include <file_manager/file_manager.hpp>
#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

using namespace big; // Hell2Pomegranate: main.cpp is inside "using namespace big" upstream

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

// Hell2Pomegranate: upstream queues the hook among its Lua hooks (main.cpp:2927-2928) and calls lovely_init later in its
// startup (main.cpp:3485-3486); here both happen in one call from the boot (src/core/rom_glue.cpp), before the hooks
// are enabled and so before the game loads any script.
void h2_init_lovely()
{
	// The empty upstream name cannot be reported if this required hook fails.
	big::hooking::detour_hook_helper::add_queue<hook_game_luaL_loadbufferx>("luaL_loadbufferx", big::hades2_symbol_to_address["luaL_loadbufferx"]);

	const auto res = lovely_init((const char *)g_file_manager.get_project_folder("plugins").get_path().u8string().c_str());
	LOG(INFO) << "lovely_init returned " << (int32_t)res;
}
