// Hell2Pomegranate: borrowed from Hell2Modding src/lua_extensions/bindings/hades/audio.cpp @ a800697 (MIT, see
// src/borrowed/h2m/LICENSE). Divergences are marked "Hell2Pomegranate:".
#include "audio.hpp"

#include "hell2pomegranate/game_path.hpp" // Hell2Pomegranate

#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>
#include <memory/gm_address.hpp>

extern "C"
{
#include "frida-gum.h"
}

namespace lua::hades::audio
{
	// Bypasses the AudioData::Data.mActors membership check in LoadVoiceBank,
	// allowing voice banks with any name to be loaded (not just registered actors).
	// The check is purely a validation gate - no data from the found mActors entry
	// is used after the check, and invalid bank names fail gracefully at the FMOD
	// file-loading stage (FMOD_ERR_FILE_NOTFOUND is silently ignored).
	//
	// Hell2Pomegranate: the arm64 equivalent. In the Mac LoadVoiceBank (0x1001096d8) the mActors search loop (0x30-byte
	// entries) has two exits that skip loading: +0x134 "b.eq exit" when the loop reaches the end without a match, and
	// +0x16c "b.eq exit" when the vector is empty. The first is redirected to the loading path at +0x170, the second
	// becomes a nop. Both are checked against their expected instruction words first.
	static void patch_LoadVoiceBank_actor_check()
	{
		static auto LoadVoiceBank_ptr = big::hades2_symbol_to_address["sgg::AudioManager::LoadVoiceBank"];
		if (!LoadVoiceBank_ptr)
		{
			LOG(WARNING) << "sgg::AudioManager::LoadVoiceBank not found in PDB; custom voice banks disabled";
			return;
		}

		constexpr uint32_t kLoopEndExit   = 0x5400dce0; // +0x134 b.eq +0x1b9c (exit)
		constexpr uint32_t kEmptyExit     = 0x5400db20; // +0x16c b.eq (exit)
		constexpr uint32_t kLoadPathStart = 0x910603e8; // +0x170 add x8, sp, #0x180
		constexpr uint32_t kLoopEndToLoad = 0x540001e0; // b.eq +0x3c (to +0x170)
		constexpr uint32_t kNop           = 0xd503201f;
		auto* code = LoadVoiceBank_ptr.as<uint32_t*>();
		if (code[0x134 / 4] != kLoopEndExit || code[0x16c / 4] != kEmptyExit || code[0x170 / 4] != kLoadPathStart)
		{
			LOG(WARNING) << "LoadVoiceBank actor-check branch not found; custom voice banks disabled";
			return;
		}

		gum_init_embedded();
		const bool ok = gum_memory_patch_code(code + 0x134 / 4,
		                                      0x170 - 0x134,
		                                      [](gpointer mem, gpointer)
		                                      {
			                                      auto* words                    = (uint32_t*)mem;
			                                      words[0]                       = kLoopEndToLoad;
			                                      words[(0x16c - 0x134) / 4] = kNop;
		                                      },
		                                      nullptr);
		if (!ok)
		{
			LOG(WARNING) << "LoadVoiceBank actor-check patch could not be written; custom voice banks disabled";
			return;
		}

		LOG(INFO) << "Patched LoadVoiceBank actor check - custom voice banks enabled";
	}

	// Hell2Pomegranate: thread_local, and the original runs for every other path (upstream leaves `output` untouched for
	// non-matching components while a bank loads, and its TODO notes fsAppendPathComponent runs on several threads).
	static thread_local std::string g_fixed_path_fsAppendPathComponent;

	static void hook_fsAppendPathComponent(const char* basePath, const char* pathComponent, char* output /*size: 512*/)
	{
		if (g_fixed_path_fsAppendPathComponent.size() && pathComponent && strstr(g_fixed_path_fsAppendPathComponent.c_str(), pathComponent))
		{
			LOG(INFO) << "setting path to " << g_fixed_path_fsAppendPathComponent.c_str() << " basePath: " << (basePath ? basePath :
			"<None>") << " | pathComponent: " << (pathComponent ? pathComponent : "<None>");
			// Hell2Pomegranate: upstream doesn't check the length. If the path doesn't fit, use the game's own path.
			if (!h2_copy_game_path(output, g_fixed_path_fsAppendPathComponent))
			{
				LOG(ERROR) << "This sound file was not used because its path is too long (the maximum is " << k_game_path_size - 1
				           << " bytes): " << g_fixed_path_fsAppendPathComponent;
				big::g_hooking->get_original<hook_fsAppendPathComponent>()(basePath, pathComponent, output);
			}
		}
		else
		{
			big::g_hooking->get_original<hook_fsAppendPathComponent>()(basePath, pathComponent, output);
		}
	}

	// Lua API: Function
	// Table: audio
	// Name: load_bank
	// Param: file_path: string: Path to the fmod .bank to load
	// Returns: bool: Returns true if bank loaded successfully.
	// The game currently use FMod Studio `2.02.23`. You can query the version by clicking checking Properties -> Details of the game `fmodstudio.dll`.
	// If your sound events correcty play but nothing can be heard, make sure that the guid of the Mixer masterBus, MixerInput output and MixerMaster id matches one from the game, one known to work is the guid that can be found inside the vanilla game file GUIDS.txt, called bus:/Game
	// You'll want to string replace the guids in the (at minimum 2) .xml files Master, Mixer, and any Metadata/Event events files that were made before the guid setup change
	static bool load_bank(const std::string& file_path_in, sol::this_environment env)
	{
		// Hell2Pomegranate: a Mod path (may use '\\').
		std::string file_path = file_path_in;
		std::replace(file_path.begin(), file_path.end(), '\\', '/');

		enum class sgg__PackageGroup : uint8_t
		{
			Base = 2 // Hell2Pomegranate: the value the Mac game passes for its own banks too (0x100077864)
		};

		static auto LoadBank_ptr = big::hades2_symbol_to_address["sgg::AudioManager::LoadBank"];
		if (LoadBank_ptr)
		{
			// Hell2Pomegranate: Mac LoadBank(eastl::string_view, PackageGroup) takes the trivially copyable 16-byte string_view
			// by value in x0/x1 (data, size) and the group in w2; upstream passes an eastl::string_view* (MSVC x64).
			static auto LoadBank = LoadBank_ptr.as_func<void(const char*, size_t, sgg__PackageGroup)>();

			static auto fsAppendPathComponent_ptr = big::hades2_symbol_to_address["fsAppendPathComponent"];
			if (fsAppendPathComponent_ptr)
			{
				static auto hook_once =
				    big::hooking::detour_hook_helper::add<hook_fsAppendPathComponent>("hook_fsAppendPathComponent", fsAppendPathComponent_ptr);

				std::string bank_name = (char*)std::filesystem::path(file_path).stem().u8string().c_str();

				g_fixed_path_fsAppendPathComponent = file_path;
				LoadBank(bank_name.c_str(), bank_name.size(), sgg__PackageGroup::Base);
				g_fixed_path_fsAppendPathComponent = "";

				return true;
			}
		}

		return false;
	}

	void init()
	{
		patch_LoadVoiceBank_actor_check();
	}

	void bind(sol::table& state)
	{
		auto ns = state.create_named("audio");
		ns.set_function("load_bank", load_bank);
	}
} // namespace lua::hades::audio
