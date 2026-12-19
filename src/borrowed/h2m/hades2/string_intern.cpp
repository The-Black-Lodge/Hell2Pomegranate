// Hell2Pomegranate: the Mac counterpart of Hell2Modding src/main.cpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE),
// lines 46-80 and 757-900: sgg::HashGuid::StringIntern and sgg::HashGuid::Lookup replaced wholesale by versions
// backed by tables 8x larger, because big mods (Zagreus Journey) intern more strings than the game's tables hold.
// When the game's table is full its StringIntern probe loop never ends and loading hangs (#15).
//
// The algorithm is rewritten from the Mac binary rather than borrowed (upstream's is decompiled x86):
// - StringIntern (0x1002afbb8): key = sgg::Hash(str, (uint32)len); open addressing over sHashes/sIndices with linear
//   probing (& 0x3ffff); a miss appends the string and a NUL to sBuffer and returns its offset, which is the
//   HashGuid id; gStringBuffer points at sBuffer, so HashGuid -> string is gStringBuffer + id everywhere (295
//   inlined readers). Lookup (0x1002b0b5c) probes the same way and returns 0 for a miss or before sInitialized.
// - Static initialisers intern strings before main(), and App::App only (re)initialises the tables while
//   sInitialized is 0 (0x10030b544). Hell2Pomegranate boots on entry to main(), so it migrates what's there: the buffer is
//   copied to the same offsets (every id handed out stays valid), the index is rebuilt, and gStringBuffer is
//   re-pointed. Research: h2-workspace notes/hell2pomegranate/research/mac-symbol-map.md section 5.
#include <hades2/pdb_symbol_map.hpp>
#include <hooks/hooking.hpp>

#include <cstdlib>
#include <cstring>
#include <shared_mutex>

namespace
{
	constexpr uint32_t original_sHashes_kSize  = 0x40000;  // probe mask 0x3ffff
	constexpr uint32_t original_sBuffer_size   = 0xc00000; // "String intern table out of space" limit
	constexpr uint32_t extended_sHashes_kSize  = original_sHashes_kSize * 8;
	constexpr uint32_t extended_sBuffer_size   = original_sBuffer_size * 8;
	constexpr uint32_t extended_max_item_count = extended_sHashes_kSize / 4 * 3; // keep probes short; never full
	constexpr uint32_t kEmpty                  = UINT32_MAX;

	uint64_t* g_hashes   = nullptr;
	uint32_t* g_indices  = nullptr;
	char* g_buffer       = nullptr;
	uint32_t g_len       = 0;
	uint32_t g_count     = 0;
	std::shared_mutex g_mutex;

	uint64_t (*g_hash)(const char*, size_t) = nullptr;
	uint32_t* g_game_sBufferLen             = nullptr; // mirrored, for anything that reads them
	uint32_t* g_game_sItemCount             = nullptr;
	bool* g_game_sInitialized               = nullptr;

	// Returns the slot holding `hash`, or the empty slot where it would go.
	uint32_t find_slot(uint64_t hash, bool& found)
	{
		uint32_t i = (uint32_t)hash & (extended_sHashes_kSize - 1);
		while (g_indices[i] != kEmpty)
		{
			if (g_hashes[i] == hash)
			{
				found = true;
				return i;
			}
			i = (i + 1) & (extended_sHashes_kSize - 1);
		}
		found = false;
		return i;
	}

	uint32_t hook_sgg_HashGuid_StringIntern(const char* input, size_t length)
	{
		if (!input)
		{
			return 0;
		}
		if (!length)
		{
			length = strlen(input);
		}
		const uint32_t len  = (uint32_t)length;
		const uint64_t hash = g_hash(input, len);

		bool found = false;
		{
			std::shared_lock l(g_mutex);
			const auto slot = find_slot(hash, found);
			if (found)
			{
				return g_indices[slot];
			}
		}

		std::unique_lock l(g_mutex);
		const auto slot = find_slot(hash, found);
		if (found)
		{
			return g_indices[slot];
		}
		if ((uint64_t)g_len + len + 1 > extended_sBuffer_size || g_count + 1 > extended_max_item_count)
		{
			LOG(ERROR) << "String intern table out of space (Hell2Pomegranate extended table): " << g_len + len + 1 << " / "
			           << extended_sBuffer_size << " bytes, " << g_count + 1 << " / " << extended_max_item_count << " strings";
			return 0;
		}
		const uint32_t id = g_len;
		memcpy(g_buffer + id, input, len);
		g_buffer[id + len] = '\0';
		g_hashes[slot]     = hash;
		g_indices[slot]    = id;
		g_len += len + 1;
		g_count++;
		*g_game_sBufferLen = g_len;
		*g_game_sItemCount = g_count;
		return id;
	}

	// Mac signature: static HashGuid Lookup(const char*, size_t), the id returned in w0.
	uint32_t hook_sgg_HashGuid_Lookup(const char* input, size_t length)
	{
		if (!input || !*g_game_sInitialized)
		{
			return 0;
		}
		if (!length)
		{
			length = strlen(input);
		}
		const uint64_t hash = g_hash(input, (uint32_t)length);

		std::shared_lock l(g_mutex);
		bool found      = false;
		const auto slot = find_slot(hash, found);
		return found ? g_indices[slot] : 0;
	}
} // namespace

// Called from the boot (main() entry, before any game thread starts) just before hooks are enabled.
void h2_init_string_intern()
{
	auto& map               = big::hades2_symbol_to_address;
	g_hash                  = map["sgg::Hash"].as_func<uint64_t(const char*, size_t)>();
	g_game_sBufferLen       = map["sgg::sBufferLen"].as<uint32_t*>();
	g_game_sItemCount       = map["sgg::sItemCount"].as<uint32_t*>();
	g_game_sInitialized     = map["sgg::sInitialized"].as<bool*>();
	auto* game_sHashes      = map["sgg::sHashes"].as<const uint64_t*>();
	auto* game_sIndices     = map["sgg::sIndices"].as<const uint32_t*>();
	auto* game_sBuffer      = map["sgg::sBuffer"].as<const char*>();
	auto* game_gStringBuffer = map["sgg::HashGuid::gStringBuffer"].as<char**>();
	const auto string_intern = map["sgg::HashGuid::StringIntern"];
	const auto lookup        = map["sgg::HashGuid::Lookup"];
	if (!g_hash || !g_game_sBufferLen || !g_game_sItemCount || !g_game_sInitialized || !game_sHashes || !game_sIndices
	    || !game_sBuffer || !game_gStringBuffer || !string_intern || !lookup)
	{
		LOG(ERROR) << "String intern extension: game symbols missing; keeping the game's tables";
		return;
	}

	g_hashes  = (uint64_t*)calloc(extended_sHashes_kSize, sizeof(uint64_t));
	g_indices = (uint32_t*)malloc(extended_sHashes_kSize * sizeof(uint32_t));
	g_buffer  = (char*)calloc(extended_sBuffer_size, 1);
	if (!g_hashes || !g_indices || !g_buffer)
	{
		LOG(ERROR) << "String intern extension: allocation failed; keeping the game's tables";
		return;
	}
	memset(g_indices, 0xff, extended_sHashes_kSize * sizeof(uint32_t));

	if (*g_game_sInitialized)
	{
		// Migrate: same offsets, so ids already handed out stay valid.
		g_len   = *g_game_sBufferLen;
		g_count = *g_game_sItemCount;
		memcpy(g_buffer, game_sBuffer, g_len);
		uint32_t migrated = 0;
		for (uint32_t i = 0; i < original_sHashes_kSize; i++)
		{
			if (game_sIndices[i] != kEmpty)
			{
				bool found      = false;
				const auto slot = find_slot(game_sHashes[i], found);
				g_hashes[slot]  = game_sHashes[i];
				g_indices[slot] = game_sIndices[i];
				migrated++;
			}
		}
		LOG(INFO) << "String intern extension: migrated " << migrated << " strings (" << g_len << " bytes) from the game's table";
	}
	else
	{
		// As the game's first StringIntern call: id 0 is the empty string. Setting sInitialized keeps App::App from
		// re-initialising the game's tables and re-pointing gStringBuffer.
		*g_game_sInitialized = true;
		hook_sgg_HashGuid_StringIntern("", 0);
	}
	*game_gStringBuffer = g_buffer;

	big::hooking::detour_hook_helper::add_queue<hook_sgg_HashGuid_StringIntern>("sgg::HashGuid::StringIntern", string_intern);
	big::hooking::detour_hook_helper::add_queue<hook_sgg_HashGuid_Lookup>("sgg::HashGuid::Lookup", lookup);
	LOG(INFO) << "String intern extension: " << extended_sHashes_kSize << " slots, " << extended_sBuffer_size / (1024 * 1024)
	          << " MB buffer (the game's: " << original_sHashes_kSize << ", " << original_sBuffer_size / (1024 * 1024) << " MB)";
}
