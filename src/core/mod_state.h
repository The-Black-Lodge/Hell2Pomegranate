// Machine-readable mod state for one game start (LOG2-02). Safe for h2macmods to parse.
#pragma once

#include <sys/types.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

// Writes "hell2pomegranate-state pid=… start_unix=… version=… mods=…" into buf (NUL-terminated).
// mods must be unknown, on, off, or failed. Returns 0 on success, -1 if arguments or buf are wrong.
int h2_format_mod_state(char *buf, size_t buf_size, pid_t pid, time_t start_unix, const char *version, const char *mods);

// Logs the state line through logf_. No-op if the log is not open. Never includes paths or account data.
void h2_log_mod_state(pid_t pid, time_t start_unix, const char *version, const char *mods);

#ifdef __cplusplus
}
#endif
