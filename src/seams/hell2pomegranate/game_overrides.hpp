// Game settings that Hell2Pomegranate sets while mods are on. See game_overrides.cpp.
#pragma once

namespace h2_game_overrides
{
	// The overlay state that the V-Sync rule keeps between frames.
	struct vsync_overlay
	{
		bool suspended = false; // true while the overlay has turned V-Sync off
		bool saved     = false; // the game value before the overlay turned it off
	};

	// Sets both debug key values to true. A null pointer is skipped. Returns how many values changed.
	int force_debug_key_values(bool* debug_keys, bool* unsafe_debug_keys);

	// Turns the game V-Sync flag off while the overlay is open, and puts the saved value back when it closes.
	// Returns true when the game flag was changed.
	bool vsync_overlay_update(vsync_overlay& state, bool overlay_open, bool* game_vsync);
} // namespace h2_game_overrides

// Hell2Pomegranate: called once at start, after the symbols are known. Mods are on.
void h2_init_game_overrides();
