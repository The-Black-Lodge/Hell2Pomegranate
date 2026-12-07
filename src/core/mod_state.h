// Machine-readable mod state for one game start (LOG2-02). Safe for h2macmods to parse.
#pragma once

#include <sys/types.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

// Writes "hell2pomegranate-state pid=… start_unix=… version=… mods=…" into buf (NUL-terminated).
// mods must be unknown, on, off, or failed. hook is optional and only when mods is failed.
// reason is optional and only when mods is off. Each extra value is one token with no spaces.
// Returns 0 on success, -1 if arguments or buf are wrong.
int h2_format_mod_state(char *buf, size_t buf_size, pid_t pid, time_t start_unix, const char *version, const char *mods,
                        const char *hook, const char *reason);

// Logs the state line through logf_. No-op if the log is not open. Never includes paths or account data.
void h2_log_mod_state(pid_t pid, time_t start_unix, const char *version, const char *mods, const char *hook, const char *reason);

// Canonical name of a required hook, or NULL if this install name is not required.
// Required hooks: ScriptManager::Load, lua_pcallk, luaL_loadbufferx, InitLua, World::Update.
const char *h2_required_hook_name(const char *install_name);

// Records the first failed required hook. A success does not clear an earlier failure.
void h2_note_required_hook(const char *install_name, int ok);

// The first failed required hook, or NULL.
const char *h2_failed_required_hook(void);

#ifdef __cplusplus
}
#endif
