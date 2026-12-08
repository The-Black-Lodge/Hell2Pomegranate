// Hell2Pomegranate: no upstream counterpart for these two rules. Hell2Modding (src/main.cpp at a800697, the
// sgg config hook thread, and src/gui/gui.cpp for the V-Sync toggle) changes the same game values on Windows.
//
// Debug keys: Hell2Modding keeps sgg::ConfigOptions::DebugKeysEnabled and UnsafeDebugKeysEnabled true. Without that,
// the vanilla debug keys stay off on the Mac. The values are plain bytes in the game's data (see the symbol map).
//
// V-Sync: while the overlay is open, the game flag sgg::gVsyncEnabled is set to false. The Mac game reads that
// flag each frame in the lambda that IrisApp::Init registers, and it changes the layer to match. IrisApp::Load
// and MiscSettingsScreen::RestoreDefaults write the flag from sgg::ConfigOptions::VSync. This code only writes
// gVsyncEnabled, so the player's setting is not changed.
//
// Both rules run on the main thread, from the frame build (h2_game_overrides_frame).
#include "game_overrides.hpp"

#include "logger/logger.hpp"

#include <hades2/pdb_symbol_map.hpp>

namespace
{
	bool* g_debug_keys_enabled        = nullptr;
	bool* g_unsafe_debug_keys_enabled = nullptr;
	bool* g_game_vsync                = nullptr;
	h2_game_overrides::vsync_overlay g_vsync_overlay;
} // namespace

int h2_game_overrides::force_debug_key_values(bool* debug_keys, bool* unsafe_debug_keys)
{
	int changed = 0;
	if (debug_keys && !*debug_keys)
	{
		*debug_keys = true;
		changed++;
	}
	if (unsafe_debug_keys && !*unsafe_debug_keys)
	{
		*unsafe_debug_keys = true;
		changed++;
	}
	return changed;
}

bool h2_game_overrides::vsync_overlay_update(vsync_overlay& state, bool overlay_open, bool* game_vsync)
{
	if (!game_vsync)
	{
		return false;
	}
	if (overlay_open && !state.suspended)
	{
		// Keep the value from before the overlay opened. A value that the game sets while the overlay is open
		// is not saved, so it is lost when the overlay closes.
		state.saved     = *game_vsync;
		state.suspended = true;
		if (*game_vsync)
		{
			*game_vsync = false;
			return true;
		}
		return false;
	}
	if (!overlay_open && state.suspended)
	{
		state.suspended = false;
		if (*game_vsync != state.saved)
		{
			*game_vsync = state.saved;
			return true;
		}
	}
	return false;
}

void h2_init_game_overrides()
{
	auto& map                  = big::hades2_symbol_to_address;
	g_debug_keys_enabled        = map["sgg::ConfigOptions::DebugKeysEnabled"].as<bool*>();
	g_unsafe_debug_keys_enabled = map["sgg::ConfigOptions::UnsafeDebugKeysEnabled"].as<bool*>();
	g_game_vsync                = map["sgg::gVsyncEnabled"].as<bool*>();

	if (!g_debug_keys_enabled || !g_unsafe_debug_keys_enabled)
	{
		LOG(ERROR) << "Debug keys: game symbols missing; vanilla debug keys stay as the game sets them";
	}
	if (!g_game_vsync)
	{
		LOG(ERROR) << "V-Sync: sgg::gVsyncEnabled missing; V-Sync is not turned off while the GUI is open";
	}
}

extern "C" void h2_game_overrides_frame(bool overlay_open)
{
	const int debug_changed = h2_game_overrides::force_debug_key_values(g_debug_keys_enabled, g_unsafe_debug_keys_enabled);
	if (debug_changed)
	{
		LOG(INFO) << "Debug keys: set " << debug_changed << " config value(s) to true";
	}
	if (h2_game_overrides::vsync_overlay_update(g_vsync_overlay, overlay_open, g_game_vsync))
	{
		LOG(INFO) << "V-Sync: " << (overlay_open ? "off while the GUI is open" : "restored after the GUI closed");
	}
}
