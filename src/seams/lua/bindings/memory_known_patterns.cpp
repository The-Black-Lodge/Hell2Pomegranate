// h2macos: see memory_known_patterns.hpp. Entries name the mod and file they come from, and what they were checked
// against in the Mac binary (Steam build 1.143476).
#include "lua/bindings/memory_known_patterns.hpp"

#include "logger/logger.hpp"

#include <cctype>
#include <cstring>
#include <hades2/pdb_symbol_map.hpp>
#include <mutex>
#include <set>

extern "C"
{
#include "frida-gum.h"
}

namespace lua::memory::known_patterns
{
	namespace
	{
		struct known_function
		{
			const char* pattern;    // as the mod writes it (IDA style), compared after normalisation
			const char* mac_symbol; // key in hades2_symbol_to_address
			const char* source;
		};

		const known_function g_functions[] = {
		    {"48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B0",
		     "sgg::Projectile::CheckProjectileImpact",
		     "zerp-WeaponFusion 1.8.1 memory_patches.lua:2"},
		    {"48 83 EC 48 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 38 89 4C 24 20 83 F9 FF 74 64 0F 57 C0 4C",
		     "sgg::ProjectileManager::Get",
		     "zerp-WeaponFusion 1.8.1 memory_patches.lua:26 (a dynamic_hook, uint64_t(int): works as is)"},
		};

		// zerp-WeaponFusion memory_patches.lua:12-20: a mid hook at CheckProjectileImpact+0x82 that resumes 8 bytes
		// later, skipping "test al, al; jnz" on IsReturningToOwner's result, so a returning projectile is treated as
		// not returning. On Mac, IsReturningToOwner(other) is inlined into the loop over other projectiles
		// (+0x9c..+0x13c and +0x22c..+0x2dc); its "returning" exits branch to +0x7c (next projectile) and its
		// "not returning" exit is +0x140. The equivalent is one branch at +0x9c straight to +0x140.
		bool apply_skip_returning_to_owner(uintptr_t function)
		{
			constexpr uint32_t kLdrbReturningFlag = 0x39593a88; // +0x9c  ldrb w8, [x20, #0x64e]
			constexpr uint32_t kTbnzReturning     = 0x3707fee8; // +0xa0  tbnz w8, #0, +0x7c
			constexpr uint32_t kLdrAfterCheck     = 0xb9490668; // +0x140 ldr  w8, [x19, #0x904]
			constexpr uint32_t kBranchToAfter     = 0x14000029; // b +0xa4 (from +0x9c to +0x140)
			const auto* code = (const uint32_t*)function;
			if (code[0x9c / 4] != kLdrbReturningFlag || code[0xa0 / 4] != kTbnzReturning || code[0x140 / 4] != kLdrAfterCheck)
			{
				LOG(ERROR) << "rom.memory: sgg::Projectile::CheckProjectileImpact doesn't match the code this patch was written for; not patched";
				return false;
			}
			gum_init_embedded();
			const bool ok = gum_memory_patch_code((gpointer)(function + 0x9c),
			                                      4,
			                                      [](gpointer mem, gpointer)
			                                      {
				                                      *(uint32_t*)mem = kBranchToAfter;
			                                      },
			                                      nullptr);
			if (!ok)
			{
				LOG(ERROR) << "rom.memory: could not write the CheckProjectileImpact patch";
			}
			return ok;
		}

		struct known_mid_hook
		{
			const char* mac_symbol;
			uintptr_t windows_offset; // what the mod adds to the pattern's address
			bool (*apply)(uintptr_t mac_function);
			const char* source;
		};

		const known_mid_hook g_mid_hooks[] = {
		    {"sgg::Projectile::CheckProjectileImpact", 0x82, apply_skip_returning_to_owner, "zerp-WeaponFusion 1.8.1 memory_patches.lua:12"},
		};

		// "48 8b c4  ?" -> "48 8B C4 ??": one space between bytes, upper case, "?" widened to "??".
		std::string normalise(const std::string& pattern)
		{
			std::string out;
			std::string token;
			auto flush = [&]
			{
				if (token.empty())
				{
					return;
				}
				if (token == "?")
				{
					token = "??";
				}
				if (!out.empty())
				{
					out += ' ';
				}
				out += token;
				token.clear();
			};
			for (const char c : pattern)
			{
				if (std::isspace((unsigned char)c))
				{
					flush();
				}
				else
				{
					token += (char)std::toupper((unsigned char)c);
				}
			}
			flush();
			return out;
		}
	} // namespace

	uintptr_t find(const std::string& pattern)
	{
		const auto wanted = normalise(pattern);
		for (const auto& f : g_functions)
		{
			if (normalise(f.pattern) == wanted)
			{
				const auto address = big::hades2_symbol_to_address[f.mac_symbol].as<uintptr_t>();
				LOG(INFO) << "rom.memory.scan_pattern: known pattern (" << f.source << ") -> " << f.mac_symbol << " at "
				          << (void*)address;
				return address;
			}
		}
		return 0;
	}

	bool apply_mid_hook(const std::string& hook_name, uintptr_t target)
	{
		static std::mutex mutex;
		static std::set<uintptr_t> applied;
		std::scoped_lock lock(mutex);
		for (const auto& h : g_mid_hooks)
		{
			const auto function = big::hades2_symbol_to_address[h.mac_symbol].as<uintptr_t>();
			if (!function || function + h.windows_offset != target)
			{
				continue;
			}
			if (applied.contains(target))
			{
				return true;
			}
			if (!h.apply(function))
			{
				return false;
			}
			applied.insert(target);
			LOG(INFO) << "rom.memory.dynamic_hook_mid '" << hook_name << "': applied the Mac equivalent (" << h.source << ")";
			return true;
		}
		return false;
	}
} // namespace lua::memory::known_patterns
