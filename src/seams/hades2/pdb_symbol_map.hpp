// Hell2Pomegranate platform seam for Hell2Modding src/hades2/pdb_symbol_map.hpp @ a800697.
//
// Upstream fills hades2_symbol_to_address from the game's PDB: demangled names without parameter lists
// ("sgg::ScriptManager::Load", "lua_pcallk"), with _2, _3... appended on collisions. The Mac executable
// carries the same names in its symbol table (#4), so the map is filled the same way from there, on first use.
#pragma once

#include "memory/gm_address.hpp"

#include <mutex>
#include <string>
#include <unordered_map>

namespace big
{
	struct hades2_symbol_map
	{
		std::unordered_map<std::string, gmAddress> m_map;
		bool m_loaded = false;
		std::mutex m_mutex;

		void load_if_needed();

		// A missing name returns a zero address and does not add an entry.
		gmAddress operator[](const std::string& name)
		{
			load_if_needed();
			const auto found = m_map.find(name);
			if (found == m_map.end())
			{
				return {};
			}
			return found->second;
		}

		bool contains(const std::string& name)
		{
			load_if_needed();
			return m_map.contains(name);
		}

		// Hell2Pomegranate: one exact symbol, by its mangled name without the Mach-O leading underscore, for example
		// "_ZNK8LuaTable8GetByRefIlEEbPKcRT_". Overloads have the same name in the map, so use this for them.
		// Returns 0 if the game does not have the symbol.
		gmAddress find_mangled(const std::string& mangled);
	};

	inline hades2_symbol_map hades2_symbol_to_address;
} // namespace big
