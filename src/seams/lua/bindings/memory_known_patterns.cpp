// h2macos: see memory_known_patterns.hpp. Entries name the mod and file they come from, and what they were checked
// against in the Mac binary (Steam build 1.143476).
#include "lua/bindings/memory_known_patterns.hpp"

#include "logger/logger.hpp"

#include <CommonCrypto/CommonDigest.h>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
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
		mid_hook_result apply_skip_returning_to_owner(uintptr_t function)
		{
			constexpr uint32_t kLdrbReturningFlag = 0x39593a88; // +0x9c  ldrb w8, [x20, #0x64e]
			constexpr uint32_t kTbnzReturning     = 0x3707fee8; // +0xa0  tbnz w8, #0, +0x7c
			constexpr uint32_t kLdrAfterCheck     = 0xb9490668; // +0x140 ldr  w8, [x19, #0x904]
			constexpr uint32_t kBranchToAfter     = 0x14000029; // b +0xa4 (from +0x9c to +0x140)
			const auto* code = (const uint32_t*)function;
			if (code[0x9c / 4] != kLdrbReturningFlag || code[0xa0 / 4] != kTbnzReturning || code[0x140 / 4] != kLdrAfterCheck)
			{
				return {false, "The game code at sgg::Projectile::CheckProjectileImpact is different from the code that this patch was tested with."};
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
				return {false, "h2macos cannot change the game code at sgg::Projectile::CheckProjectileImpact."};
			}
			return {true, ""};
		}

		const known_mid_hook g_mid_hooks[] = {
		    {"sgg::Projectile::CheckProjectileImpact",
		     0x82,
		     "zerp-WeaponFusion",
		     "1.8.1",
		     "memory_patches.lua",
		     "ebffce4a98c26ee034d33538391ec7eb4855cca41d6275d728513594e44fefb1",
		     13,
		     18,
		     apply_skip_returning_to_owner},
		};

		// The file's SHA-256 in lower case, or an empty string if it can't be read.
		std::string file_sha256(const std::string& path)
		{
			std::error_code ec;
			// Lua files are small. This stops early if the path is something else.
			if (!std::filesystem::is_regular_file(path, ec) || std::filesystem::file_size(path, ec) > 16 * 1024 * 1024 || ec)
			{
				return {};
			}
			std::ifstream file(path, std::ios::binary);
			CC_SHA256_CTX context;
			CC_SHA256_Init(&context);
			char buffer[4096];
			while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0)
			{
				CC_SHA256_Update(&context, buffer, (CC_LONG)file.gcount());
			}
			if (!file.eof())
			{
				return {};
			}
			unsigned char digest[CC_SHA256_DIGEST_LENGTH];
			CC_SHA256_Final(digest, &context);
			std::string out;
			for (const auto byte : digest)
			{
				out += std::format("{:02x}", byte);
			}
			return out;
		}

		// The name of the mod that a file belongs to, for messages.
		std::string mod_of(const std::string& path)
		{
			const std::string plugins = "/plugins/";
			const auto start          = path.rfind(plugins);
			const auto end            = start == std::string::npos ? start : path.find('/', start + plugins.size());
			return end == std::string::npos ? "an unknown mod" : path.substr(start + plugins.size(), end - start - plugins.size());
		}

		// Why this callback isn't the one that the equivalent was tested with, or an empty string if it is.
		std::string caller_problem(const known_mid_hook& hook, const mid_hook_caller& caller)
		{
			const auto expected = std::format("/plugins/{}/{}", hook.mod, hook.file);
			if (!caller.file.starts_with('/') || !std::filesystem::path(caller.file).lexically_normal().string().ends_with(expected))
			{
				return "The callback is from a different mod or file.";
			}
			const auto sha256 = file_sha256(caller.file);
			if (sha256.empty())
			{
				return "h2macos cannot read the mod file.";
			}
			if (sha256 != hook.sha256)
			{
				return "The mod file is different from the tested file.";
			}
			if (caller.first_line != hook.first_line || caller.last_line != hook.last_line)
			{
				return "The callback is different from the tested callback.";
			}
			return {};
		}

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

	mid_hook_result apply_mid_hook(const std::string& hook_name, uintptr_t target, const mid_hook_caller& caller)
	{
		return apply_mid_hook(g_mid_hooks, hook_name, target, caller);
	}

	mid_hook_result apply_mid_hook(std::span<const known_mid_hook> hooks, const std::string& hook_name, uintptr_t target, const mid_hook_caller& caller)
	{
		static std::mutex mutex;
		static std::set<uintptr_t> applied;
		std::scoped_lock lock(mutex);
		for (const auto& h : hooks)
		{
			const auto function = big::hades2_symbol_to_address[h.mac_symbol].as<uintptr_t>();
			if (!function || function + h.windows_offset != target)
			{
				continue;
			}
			// Check this every time. If the patch is already in use, a changed callback still isn't supported.
			auto problem = caller_problem(h, caller);
			if (problem.empty() && !applied.contains(target))
			{
				problem = h.apply(function).error;
			}
			if (!problem.empty())
			{
				LOG(ERROR) << "rom.memory.dynamic_hook_mid '" << hook_name << "': not applied for " << mod_of(caller.file) << ". "
				           << problem << " Tested with: " << h.mod << " " << h.version << " " << h.file
				           << ". Examine this mod again.";
				return {false, problem};
			}
			if (applied.insert(target).second)
			{
				LOG(INFO) << "rom.memory.dynamic_hook_mid '" << hook_name << "': applied the Mac equivalent (" << h.mod << " "
				          << h.version << " " << h.file << ":" << h.first_line << ")";
			}
			return {true, ""};
		}
		const std::string problem = "There is no Mac equivalent for this location.";
		LOG(ERROR) << "rom.memory.dynamic_hook_mid '" << hook_name << "': not applied for " << mod_of(caller.file) << ". " << problem;
		return {false, problem};
	}
} // namespace lua::memory::known_patterns
