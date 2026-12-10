// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/lua/lua_module.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once
#include "load_module_result.hpp"
#include "lua/bindings/gui_element.hpp"
// Hell2Pomegranate: no runtime_func_t.hpp / type_info_t.hpp / lua_patch.hpp: rom.memory is an Unsupported API on macOS
// (x86-only code generation and patching), so its per-module state below is cut too (ADR 0003).
#include "lua/sol_include.hpp"
#include "module_info.hpp"
#include "toml_v2/config_file.hpp"

#include <ankerl/unordered_dense.h>
#include <memory>
#include <shared_mutex>
#include <thunderstore/v1/manifest.hpp>

namespace big
{
	class lua_module
	{
	protected:
		module_info m_info;

		sol::environment m_env;

	public:
		using on_lua_module_init_t = std::function<void(sol::environment&)>;

		struct lua_module_data
		{
			std::vector<sol::protected_function> m_on_all_mods_loaded_callbacks;

			std::vector<std::unique_ptr<lua::gui::gui_element>> m_menu_bar_callbacks;
			std::vector<std::unique_ptr<lua::gui::gui_element>> m_always_draw_independent_gui;
			std::vector<std::unique_ptr<lua::gui::gui_element>> m_independent_gui;

			// Hell2Pomegranate: m_registered_patches, m_allocated_memory and the m_dynamic_hook*/m_dynamic_call_jit_functions
			// members (rom.memory state) are cut.

			ankerl::unordered_dense::map<std::string, std::vector<sol::protected_function>> m_file_watchers;

			std::vector<std::unique_ptr<toml_v2::config_file>> m_config_files;
		};

		std::shared_mutex m_file_watcher_mutex;

		lua_module_data m_data;

		size_t m_error_count = 0;

		lua_module(const module_info& module_info, sol::state_view& state);
		lua_module(const module_info& module_info, sol::environment& env);

	private:
		void init();

	public:

		virtual void cleanup();
		~lua_module();

		static inline auto get_PLUGIN_table(sol::environment& env)
		{
			return env["_PLUGIN"].get_or_create<sol::table>();
		}

		const std::filesystem::path& path() const;
		const ts::v1::manifest& manifest() const;
		const std::string& guid() const;

		// Hell2Pomegranate: dev mode overlay (#111). The module info for the DEV MODE menu and the Mod Info
		// window. m_info is protected and these callers are not friends, so they read it through this accessor.
		const module_info& info() const { return m_info; }

		load_module_result load_and_call_plugin(sol::state_view& state);

		sol::environment& env();

		static std::string guid_from(sol::this_environment this_env);
		static big::lua_module* this_from(sol::this_environment this_env);
	};
} // namespace big
