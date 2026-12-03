// Hell2Pomegranate platform seam for ReturnOfModdingBase src/threads/util.hpp @ 693360501a.
// Upstream records its own threads' IDs so it can suspend every other thread while hooking (Windows). frida-gum
// patches safely without that, so only the ID set (and a GetCurrentThreadId that borrowed code calls) remains.
#pragma once

#include <ankerl/unordered_dense.h>
#include <cstdint>
#include <pthread.h>

namespace big::threads
{
	inline ankerl::unordered_dense::set<uint64_t> g_rom_thread_ids;
} // namespace big::threads

inline uint64_t GetCurrentThreadId()
{
	uint64_t id = 0;
	pthread_threadid_np(nullptr, &id);
	return id;
}
