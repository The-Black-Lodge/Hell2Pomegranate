// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/input/hotkey.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once

#include <ankerl/unordered_dense.h>
#include <filesystem>
#include <toml.hpp>

namespace big
{
	class hotkey
	{
		std::string m_name;
		toml::node* m_vk_string = nullptr;
		uint8_t m_vk_value = 0; // Hell2Pomegranate: set in the constructor; upstream leaves it unset until init_hotkeys
		uint8_t m_default_vk;

	public:
		hotkey() = delete;
		hotkey(const std::string& name, uint8_t default_vk);

		~hotkey();

		const uint8_t get_vk_value() const;
		void set_vk_value(uint8_t new_vk);

		static inline ankerl::unordered_dense::map<std::string, hotkey*> hotkeys;
		static inline std::filesystem::path m_file_path;
		static inline toml::table m_table;
		static inline toml::table m_last_saved_table;
		// Hell2Pomegranate: true if the hotkey file is there but could not be read. Then nothing is saved, so the
		// file stays as it is.
		static inline bool m_load_failed = false;
		static void init_hotkeys();
		static void save_hotkeys_if_needed();
		static void save_hotkeys();
	};
} // namespace big
