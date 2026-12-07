// Hell2Pomegranate platform seam for Hell2Modding src/hades2/pdb_symbol_map.hpp @ a800697: see the header.
#include "hades2/pdb_symbol_map.hpp"

#include "logger/logger.hpp"

#include <cxxabi.h>
#include <cstdlib>
#include <cstring>

extern "C"
{
#include "frida-gum.h"
}

namespace big
{
	// "sgg::ScriptManager::Load(char const*)" -> "sgg::ScriptManager::Load". Template arguments and the like
	// inside the name are kept; only the trailing parameter list (and any cv/ref qualifiers) is dropped.
	static std::string strip_parameters(const std::string& demangled)
	{
		int depth = 0;
		for (size_t i = demangled.size(); i-- > 0;)
		{
			const char c = demangled[i];
			if (c == ')')
			{
				depth++;
			}
			else if (c == '(')
			{
				if (--depth == 0)
				{
					return demangled.substr(0, i);
				}
			}
		}
		return demangled;
	}

	static void insert_unique(std::unordered_map<std::string, gmAddress>& map, const std::string& name, uint64_t address)
	{
		if (!map.contains(name))
		{
			map[name] = address;
			return;
		}
		for (int counter = 2;; counter++)
		{
			auto new_name = name + "_" + std::to_string(counter);
			if (!map.contains(new_name))
			{
				map[new_name] = address;
				return;
			}
		}
	}

	struct enumeration
	{
		std::unordered_map<std::string, gmAddress>* map;
		bool underscored; // whether names keep the Mach-O leading underscore ("__ZN...", "_lua_pcallk")
	};

	static gboolean detect_convention(const GumSymbolDetails* details, gpointer user_data)
	{
		if (details->name && std::strncmp(details->name, "__Z", 3) == 0)
		{
			*static_cast<bool*>(user_data) = true;
			return FALSE;
		}
		return TRUE;
	}

	static gboolean on_symbol(const GumSymbolDetails* details, gpointer user_data)
	{
		auto& e = *static_cast<enumeration*>(user_data);
		if (details->type == GUM_SYMBOL_SECTION || !details->address || !details->name || !details->name[0])
		{
			return TRUE;
		}
		const char* name = details->name;
		if (e.underscored && name[0] == '_')
		{
			name++;
		}
		if (name[0] == '_' && name[1] == 'Z')
		{
			int status      = 0;
			char* demangled = abi::__cxa_demangle(name, nullptr, nullptr, &status);
			if (status == 0 && demangled)
			{
				insert_unique(*e.map, strip_parameters(demangled), details->address);
			}
			std::free(demangled);
		}
		else
		{
			insert_unique(*e.map, name, details->address);
		}
		return TRUE;
	}

	void hades2_symbol_map::load_if_needed()
	{
		std::lock_guard lock(m_mutex);
		if (m_loaded)
		{
			return;
		}
		gum_init_embedded();
		GumModule* main_module = gum_process_get_main_module();
		enumeration e{&m_map, false};
		gum_module_enumerate_symbols(main_module, detect_convention, &e.underscored);
		gum_module_enumerate_symbols(main_module, on_symbol, &e);
		m_loaded = true;
		LOG(INFO) << "Symbol map: " << m_map.size() << " names from the game's symbol table";
	}

	gmAddress hades2_symbol_map::find_mangled(const std::string& mangled)
	{
		gum_init_embedded();
		GumModule* main_module = gum_process_get_main_module();
		// frida-gum can give Mach-O names with or without the leading underscore (see detect_convention).
		for (const auto& name : {"_" + mangled, mangled})
		{
			if (const GumAddress address = gum_module_find_symbol_by_name(main_module, name.c_str()))
			{
				return static_cast<uint64_t>(address);
			}
		}
		return 0;
	}
} // namespace big
