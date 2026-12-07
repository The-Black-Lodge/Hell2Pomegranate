// Startup logs under ~/Library/Logs/Hell2Pomegranate. Each game start gets its own file.
// Automatic tests call these functions with temporary folders.
#pragma once

#include <stddef.h>
#include <sys/types.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
	H2_PROBE_KEEP = 10,
	H2_PROBE_MAX_ONE = 2 * 1024 * 1024,
	H2_PROBE_HEAD = 256 * 1024,
	H2_PROBE_TAIL = 768 * 1024,
	H2_PROBE_MAX_TOTAL = 15 * 1024 * 1024,
};

// True if the name is a dated startup log, or the legacy probe.log file.
int h2_probe_log_recognized(const char *name);

// Builds probe-YYYYMMDD-HHMMSS-<pid>.log. Returns memory to free(), or NULL.
char *h2_probe_log_name(time_t when, pid_t pid);

// Opens a new startup log in log_dir. Migrates a legacy probe.log, removes old
// recognized logs past the keep limit, and points probe.log at the new file.
// Returns the path of the new log (free it), or NULL. Failures never abort the game.
char *h2_probe_log_begin(const char *log_dir, pid_t pid, time_t when);

// If the log is over max_bytes, keeps the first head_bytes and last tail_bytes and
// marks the omitted middle. Rewrites that same file, so an open append handle keeps
// writing to it. Newest lines already on disk stay. Returns 0 on success.
// Uses the same lock as h2_probe_log_lock.
int h2_probe_log_trim(const char *log_path, size_t max_bytes, size_t head_bytes, size_t tail_bytes);

// The lock shared by the probe log writer and the trim. A holder may call the trim.
void h2_probe_log_lock(void);
void h2_probe_log_unlock(void);

// True when a trim is due this many seconds after the log opened.
// Trims at 5 seconds, 15 seconds, and every 60 seconds after that. They do not stop.
int h2_probe_log_trim_due(int seconds_from_start);

// Removes recognized older logs. Never removes current_path. May remove more than
// (keep_count - 1) older files when the total size is over max_total.
int h2_probe_log_cleanup(const char *log_dir, const char *current_path, int keep_count, size_t max_total);

#ifdef __cplusplus
}
#endif
