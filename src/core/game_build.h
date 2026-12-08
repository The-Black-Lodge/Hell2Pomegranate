// Tested game builds. An untested build gets a warning in the log (ADR 0007).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// True when short_version is CFBundleShortVersionString of a tested game.
int h2_game_build_is_tested(const char *short_version);

// The game's CFBundleShortVersionString, or NULL. The caller frees it.
char *h2_copy_game_short_version(void);

#ifdef __cplusplus
}
#endif
