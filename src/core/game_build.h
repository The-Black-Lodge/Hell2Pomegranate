// Tested game builds. An untested build keeps mods off unless the player allows it (ADR 0007).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// True when short_version is CFBundleShortVersionString of a tested game.
int h2_game_build_is_tested(const char *short_version);

// True when config text has [Game] and Allow Untested Build = true.
int h2_config_text_allows_untested_build(const char *text);

// True when path is a regular file (not a link) whose text allows an untested build.
int h2_config_file_allows_untested_build(const char *path);

// True when this build should keep mods off.
int h2_untested_build_blocks_mods(const char *short_version, const char *config_path);

// The game's CFBundleShortVersionString, or NULL. The caller frees it.
char *h2_copy_game_short_version(void);

#ifdef __cplusplus
}
#endif
