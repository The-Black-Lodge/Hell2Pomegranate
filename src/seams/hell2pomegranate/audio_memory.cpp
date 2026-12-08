// Hell2Pomegranate: no upstream counterpart. The Mac game gives FMOD a fixed memory pool: AudioManager::Initialize
// (0x100107270) mallocs sgg::AudioManager::sMemoryPoolSize bytes (set in App::Initialize from the
// AudioMemoryPoolSize and AudioMemoryPoolVoiceSize config options, in MB) and passes it to FMOD_Memory_Initialize.
// Big audio mods (Zagreus Journey's Hades 1 banks) run it out: FMOD error 38, "Not enough memory or resources", on
// ordinary sounds and voice banks. With a size of 0 the game takes its other branch and gives FMOD its own
// malloc/realloc/free callbacks (fmodAlloc, 0x1001087e0), so FMOD grows as it needs. This sets the size to 0 just
// before AudioManager::Initialize runs.
// AudioMemoryPoolVoiceSize is not set here. App::Initialize adds it to the pool size, but this hook sets the
// final size to 0 after that, so the voice size has no effect on the Mac (checked in the binary, build 143476).
#include "logger/logger.hpp"

#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

#include <cstdint>

namespace
{
	int* g_sMemoryPoolSize = nullptr;

	// sgg::AudioManager::Initialize(ResourceDirectory, ResourceDirectory, bool)
	uint64_t hook_sgg_AudioManager_Initialize(int content_dir, int audio_dir, bool flag)
	{
		if (g_sMemoryPoolSize && *g_sMemoryPoolSize > 0)
		{
			LOG(INFO) << "FMOD memory: replacing the game's fixed " << *g_sMemoryPoolSize / (1024 * 1024)
			          << " MB pool with the system allocator";
			*g_sMemoryPoolSize = 0;
		}
		return big::g_hooking->get_original<hook_sgg_AudioManager_Initialize>()(content_dir, audio_dir, flag);
	}
} // namespace

void h2_init_audio_memory()
{
	auto& map          = big::hades2_symbol_to_address;
	g_sMemoryPoolSize  = map["sgg::AudioManager::sMemoryPoolSize"].as<int*>();
	const auto initialize = map["sgg::AudioManager::Initialize"];
	if (!g_sMemoryPoolSize || !initialize)
	{
		LOG(ERROR) << "FMOD memory: game symbols missing; keeping the game's fixed pool";
		return;
	}
	big::hooking::detour_hook_helper::add_queue<hook_sgg_AudioManager_Initialize>("sgg::AudioManager::Initialize", initialize);
}
