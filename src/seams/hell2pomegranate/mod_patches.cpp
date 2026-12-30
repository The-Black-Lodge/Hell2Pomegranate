// Hell2Pomegranate: see mod_patches.hpp. Each entry names the mod version it was written against and why it exists.
#include "hell2pomegranate/mod_patches.hpp"

#include "logger/logger.hpp"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

namespace hell2pomegranate::mod_patches
{
	namespace
	{
		struct known_mod_patch
		{
			const char* mod_folder; // plugins/<mod_folder>/...
			const char* file;       // relative to the mod folder, with '/'
			const char* anchor;     // text that must occur exactly once
			const char* insert_before_anchor;
			const char* source;
			const char* private_functions = nullptr; // a name given to register_private, or nullptr
		};

		// NikkelM-Zagreus_Journey 1.3.0, Scripts/Meta/FileHandling.lua (mod.ConfirmHadesInstallation): it accepts a
		// Hades 1 folder only if it holds x64\Hades.exe or Hades.exe, and its automatic search never reaches
		// steamapps/common from inside Hades II.app (#15). Steam's Mac Hades 1 is common/Hades/Game.macOS.app, with
		// the content folder the mod reads under Contents/Resources and the executable at Contents/MacOS/Game.macOS.
		// This inserts a Mac search before the Windows one: common/Hades/Game.macOS.app/Contents/Resources, and the
		// Mac app inside any folder the mod already tries (so a hadesGameFolder setting works too).
		constexpr const char* kZagreusJourneyMacHades = R"LUA(	-- Hell2Pomegranate (known mod patch, #15): find Steam's Mac Hades 1 (Hades/Game.macOS.app/Contents/Resources).
	do
		local hell2pomegranateCommon = rom.paths.Content()
		for _ = 1, 5 do
			hell2pomegranateCommon = rom.path.get_parent(hell2pomegranateCommon)
		end
		local hell2pomegranateCandidates = { rom.path.combine(hell2pomegranateCommon, "Hades\\Game.macOS.app\\Contents\\Resources") }
		for _, candidateFolder in ipairs(candidateFolders) do
			table.insert(hell2pomegranateCandidates, rom.path.combine(candidateFolder, "Game.macOS.app\\Contents\\Resources"))
			table.insert(hell2pomegranateCandidates, rom.path.combine(candidateFolder, "Contents\\Resources"))
			table.insert(hell2pomegranateCandidates, candidateFolder)
		end
		for _, candidateFolder in ipairs(hell2pomegranateCandidates) do
			if rom.path.exists(rom.path.combine(rom.path.get_parent(candidateFolder), "MacOS\\Game.macOS"))
				and rom.path.exists(rom.path.combine(candidateFolder, "Content")) then
				mod.hadesGameFolder = candidateFolder
				mod.DebugPrint("Hades installation found at " .. mod.hadesGameFolder .. " (macOS)", 3)
				return true
			end
		end
	end

)LUA";

		// zerp-MelSkin 1.25.0, memory_patches.lua: mod.UpdateCustomLaurelHue sets the hue of the laurel cinders. It
		// reads and writes game memory at fixed addresses in the Windows Hades2.exe (base + 0x550cf0, base + 0xA6C50),
		// and uses its fallback only on the Microsoft Store build. On macOS, rom.memory.get_module_base_address raises,
		// and the error stops MelSkin's on_ready (#152). This sets the same hue with the private set_animation_hue
		// (animation_hue_lua.cpp), and skips the Windows code.
		constexpr const char* kMelSkinLaurelHue = R"LUA(-- Hell2Pomegranate (known mod patch, #152): the code below uses addresses in the Windows game. This sets the same hue.
do
	local hell2pomegranateNames = {
		"CustomLaurelBurnA", "CustomLaurelBurnB", "CustomLaurelBurnC", "CustomLaurelBurnD",
		"CustomLaurelBurnA_Ambient", "CustomLaurelBurnB_Ambient", "CustomLaurelBurnC_Ambient", "CustomLaurelBurnD_Ambient",
	}
	function mod.UpdateCustomLaurelHue(hue)
		for _, name in ipairs(hell2pomegranateNames) do
			hell2pomegranate.set_animation_hue(name, hue)
		end
	end
	return
end

)LUA";

		// zerp-AmbientLightingRando 0.0.1, imgui.lua: SetMapAmbientLight, GetMapAmbientLight and ResetMapAmbientLight
		// read and write the ambient light of the current map at fixed addresses in the Windows Hades2.exe (the
		// sgg::World pointer at base + 0x4DCC1B0). On macOS, rom.memory.get_module_base_address raises, and the error
		// stops imgui.lua, so the mod has no window and changes no light (#154). Two patches: the first puts the
		// Windows code in a block that does not run, the second ends the block and adds the same three functions with
		// the private ambient_light functions (ambient_light_lua.cpp). The rest of the file runs as before.
		constexpr const char* kAmbientLightSkipWindows = R"LUA(-- Hell2Pomegranate (known mod patch, #154): the code from here to the ImGui window uses addresses in the Windows game. It does not run.
if false then
)LUA";

		constexpr const char* kAmbientLightMacFunctions = R"LUA(end
-- Hell2Pomegranate (known mod patch, #154): the same functions, for the light of the current map on macOS.
function SetMapAmbientLight(vector)
	vector = vector or {}
	local r, g, b = hell2pomegranate.get_map_ambient_light()
	if r == nil then
		return
	end
	hell2pomegranate.set_map_ambient_light(vector[1] or r, vector[2] or g, vector[3] or b)
end

function GetMapAmbientLight()
	local r, g, b = hell2pomegranate.get_map_ambient_light()
	if r == nil then
		return { 0, 0, 0 }
	end
	return { r, g, b }
end

function ResetMapAmbientLight()
	local r, g, b = hell2pomegranate.get_map_default_ambient_light()
	if r ~= nil then
		SetMapAmbientLight({ r, g, b })
	end
end

)LUA";

		// zerp-MelModelSwap 0.2.0, granny_anim_swap.lua: a dynamic_hook on sgg::GrannyAnimation::Create gives Melinoë the
		// animations of her new model and puts the staff in her hand. GrowStaticVertexBuffer makes the 10 MB static
		// vertex buffer of shader effect 34 into 20 MB (without it, meshes can show as pink cylinders). Both need
		// patterns, offsets or addresses of the Windows Hades2.exe. On macOS, rom.memory.get_module_base_address raises,
		// and the mod catches the error and skips the rest of the file (#156, #160). Six patches with the private
		// model_swap functions (model_swap_lua.cpp):
		// 1. and 2. do not run the base address check, which returns from the file;
		// 3. use the Mac address of GrannyAnimation::Create. The mod does not hook if it is null;
		// 4. start a block that does not run, before the Windows buffer code;
		// 5. end that block, and give GrowStaticVertexBuffer the Mac layout. The mod's own call then runs it. The call is
		//    in an if block of the mod, so this ends that block too, and starts a new one for the mod's own `end`;
		// 6. return before the last part, which writes to the Windows code to stop two log errors.
		constexpr const char* kModelSwapSkipBaseAddress = R"LUA(-- Hell2Pomegranate (known mod patch, #160): macOS has no Windows base address. This check does not run.
if false then
)LUA";

		constexpr const char* kModelSwapEndBaseAddress = "end\n\n";

		constexpr const char* kModelSwapAddress = R"LUA(-- Hell2Pomegranate (known mod patch, #160): the Mac address of the same function.
granny_anim_create_addr = rom.memory.pointer.new(hell2pomegranate.granny_animation_create_address() or 0)
)LUA";

		constexpr const char* kModelSwapSkipBuffer = R"LUA(-- Hell2Pomegranate (known mod patch, #160): the code from here to the call of GrowStaticVertexBuffer uses addresses in the Windows game. It does not run.
if false then
)LUA";

		constexpr const char* kModelSwapMacBuffer = R"LUA(end
end
-- Hell2Pomegranate (known mod patch, #160): the same function, with the Mac layout.
function GrowStaticVertexBuffer(effect, new_size, old_size)
    return hell2pomegranate.grow_static_vertex_buffer(effect, new_size, old_size)
end
do
    )LUA";

		constexpr const char* kModelSwapSkipLogPatch = R"LUA(-- Hell2Pomegranate (known mod patch, #160): the code below writes to the code of the Windows game. It does not run.
do return end

)LUA";

		const known_mod_patch g_patches[] = {
		    {"NikkelM-Zagreus_Journey",
		     "Scripts/Meta/FileHandling.lua",
		     "\tfor _, candidateFolder in ipairs(candidateFolders) do\n\t\t-- Steam and Epic ship the executable in an x64 subfolder",
		     kZagreusJourneyMacHades,
		     "NikkelM-Zagreus_Journey 1.3.0: accept Steam's Mac Hades 1 install (#15)"},
		    {"zerp-MelSkin",
		     "memory_patches.lua",
		     "local isMicrosoftStore = rom.paths.GameInstall() ~= rom.paths.Ship()",
		     kMelSkinLaurelHue,
		     "zerp-MelSkin 1.25.0: set the laurel cinder hue without the Windows memory addresses (#152)",
		     "animation_hue"},
		    {"zerp-AmbientLightingRando",
		     "imgui.lua",
		     "local base_address = rom.memory.get_module_base_address()",
		     kAmbientLightSkipWindows,
		     "zerp-AmbientLightingRando 0.0.1: do not run the Windows memory code (#154)",
		     "ambient_light"},
		    {"zerp-AmbientLightingRando",
		     "imgui.lua",
		     "rom.gui.add_imgui(function ()",
		     kAmbientLightMacFunctions,
		     "zerp-AmbientLightingRando 0.0.1: get and set the ambient light of the map on macOS (#154)",
		     "ambient_light"},
		    {"zerp-MelModelSwap",
		     "granny_anim_swap.lua",
		     "local ok, base_address = pcall(rom.memory.get_module_base_address)",
		     kModelSwapSkipBaseAddress,
		     "zerp-MelModelSwap 0.2.0: do not stop at the Windows base address (#160)",
		     "model_swap"},
		    {"zerp-MelModelSwap",
		     "granny_anim_swap.lua",
		     "local ani_swap_lookup = {",
		     kModelSwapEndBaseAddress,
		     "zerp-MelModelSwap 0.2.0: keep the animation table (#160)",
		     "model_swap"},
		    {"zerp-MelModelSwap",
		     "granny_anim_swap.lua",
		     "if not granny_anim_create_addr:is_null() then",
		     kModelSwapAddress,
		     "zerp-MelModelSwap 0.2.0: hook sgg::GrannyAnimation::Create at its Mac address (#160)",
		     "model_swap"},
		    {"zerp-MelModelSwap",
		     "granny_anim_swap.lua",
		     "-- TODO: remove once this is part of h2m",
		     kModelSwapSkipBuffer,
		     "zerp-MelModelSwap 0.2.0: do not run the Windows buffer code (#160)",
		     "model_swap"},
		    {"zerp-MelModelSwap",
		     "granny_anim_swap.lua",
		     "GrowStaticVertexBuffer(34, 0x1400000, 0xA00000)",
		     kModelSwapMacBuffer,
		     "zerp-MelModelSwap 0.2.0: grow the static vertex buffer of shader effect 34 on macOS (#160)",
		     "model_swap"},
		    {"zerp-MelModelSwap",
		     "granny_anim_swap.lua",
		     "-- TODO: remove once we can ship sdb alongside the gpk",
		     kModelSwapSkipLogPatch,
		     "zerp-MelModelSwap 0.2.0: do not write to the Windows code (#160)",
		     "model_swap"},
		};

		bool ends_with(const std::string& s, const std::string& suffix)
		{
			return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
		}

		std::map<std::string, const luaL_Reg*>& private_registry()
		{
			static std::map<std::string, const luaL_Reg*> registry;
			return registry;
		}

		std::mutex& private_mutex()
		{
			static std::mutex mutex;
			return mutex;
		}

		const luaL_Reg* find_private(const char* name)
		{
			std::lock_guard lock(private_mutex());
			const auto found = private_registry().find(name);
			return found == private_registry().end() ? nullptr : found->second;
		}

		// The patches that apply to `path`, in `out`. `private_functions` is the name of the private functions that
		// they use, or nullptr.
		bool apply_patches(const std::string& path, std::string& out, const char*& private_functions)
		{
			private_functions = nullptr;
			bool loaded  = false;
			std::vector<const char*> applied; // logged only when all patches of the file apply
			bool patched = false;
			for (const auto& p : g_patches)
			{
				if (!ends_with(path, std::string("/") + p.mod_folder + "/" + p.file))
				{
					continue;
				}
				if (!loaded)
				{
					std::ifstream file(path, std::ios::binary);
					if (!file)
					{
						return false;
					}
					std::stringstream buffer;
					buffer << file.rdbuf();
					out    = buffer.str();
					loaded = true;
				}
				const auto at = out.find(p.anchor);
				if (at == std::string::npos || out.find(p.anchor, at + 1) != std::string::npos)
				{
					LOG(ERROR) << "Known mod patch not applied (" << p.source << "): " << p.file
					           << " does not contain the expected text exactly once. The mod may have been updated.";
					return false;
				}
				out.insert(at, p.insert_before_anchor);
				patched = true;
				if (p.private_functions)
				{
					private_functions = p.private_functions;
				}
				applied.push_back(p.source);
			}
			for (const char* source : applied)
			{
				LOG(INFO) << "Known mod patch applied: " << source;
			}
			return patched;
		}

		int push_load_error(lua_State* L)
		{
			lua_pushnil(L);
			lua_insert(L, -2);
			return 2; // nil, message (as loadfile)
		}

		// Sets the _ENV upvalue of the function on top of the stack, found by its name.
		void set_env(lua_State* L, int env_index)
		{
			for (int i = 1;; i++)
			{
				const char* name = lua_getupvalue(L, -1, i);
				if (!name)
				{
					return;
				}
				lua_pop(L, 1);
				if (std::strcmp(name, "_ENV") == 0)
				{
					lua_pushvalue(L, env_index);
					lua_setupvalue(L, -2, i);
					return;
				}
			}
		}
	} // namespace

	bool apply(const std::string& path, std::string& out)
	{
		const char* private_functions = nullptr;
		return apply_patches(path, out, private_functions);
	}

	void register_private(const char* name, const luaL_Reg* functions)
	{
		std::lock_guard lock(private_mutex());
		private_registry()[name] = functions;
	}

	int load(lua_State* L, const std::string& path, const char* mode, int env_index)
	{
		std::string patched;
		const char* private_name = nullptr;
		if (!apply_patches(path, patched, private_name))
		{
			return -1;
		}
		const std::string chunk_name = "@" + path;
		if (!private_name)
		{
			if (luaL_loadbufferx(L, patched.data(), patched.size(), chunk_name.c_str(), mode) != LUA_OK)
			{
				return push_load_error(L);
			}
			if (env_index)
			{
				set_env(L, env_index);
			}
			return 1;
		}

		const luaL_Reg* functions = find_private(private_name);
		if (!functions)
		{
			LOG(ERROR) << "Known mod patch not applied: Hell2Pomegranate has no private functions named " << private_name
			           << ". " << path << " loads unchanged.";
			return -1;
		}
		const std::string wrapped = "local hell2pomegranate = ...; return function(...) " + patched + "\nend";
		if (luaL_loadbufferx(L, wrapped.data(), wrapped.size(), chunk_name.c_str(), mode) != LUA_OK)
		{
			return push_load_error(L);
		}
		lua_newtable(L);
		luaL_setfuncs(L, functions, 0);
		if (lua_pcall(L, 1, 1, 0) != LUA_OK)
		{
			return push_load_error(L);
		}
		if (env_index)
		{
			set_env(L, env_index);
		}
		return 1;
	}
} // namespace hell2pomegranate::mod_patches
