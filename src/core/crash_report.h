// Crash reports (#81). When the game crashes or stops, this writes one text report for each process, so a user can
// send it to the maintainer. Modeled on Hell2Modding's exception handler (ReturnOfModdingBase
// src/logger/exception_handler.cpp and stack_trace.cpp; Hell2Modding src/main.cpp:2798), which writes a stack trace
// and a minidump. A Mac minidump has no good equivalent, so this writes text only.
//
// The report goes in the mod folder: crash-YYYYMMDD-HHMMSS-<pid>.txt, local time. A name that exists is never
// replaced: -1, -2 ... -99 are added. Nothing here removes or changes an existing report.
//
// The signal handler uses only async-signal-safe calls. Everything that needs memory or locks is done before a crash,
// by the setup functions below.
#pragma once

#include <stddef.h>
#include <sys/types.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
	H2_CRASH_MAX_REPORT = 512 * 1024,
	H2_CRASH_MOD_LOG_TAIL = 64 * 1024,
	H2_CRASH_STARTUP_LOG_TAIL = 16 * 1024,
	H2_CRASH_MAX_FRAMES = 128,
	H2_CRASH_MAX_SUFFIX = 99,
};

// ---- Setup. Not signal-safe. ----

// report_dir: the mod folder. fallback_dir: used if report_dir cannot be opened (for example, before the first start
// made the mod folder). A NULL argument keeps the value that was set before.
void h2_crash_set_folders(const char *report_dir, const char *fallback_dir);
// The logs whose last lines go in the report. A NULL argument keeps the value that was set before.
void h2_crash_set_logs(const char *mod_log, const char *startup_log);
// Text at the top of the report: versions and the game build. Copied.
void h2_crash_set_header(const char *text);
// Enabled mods and versions, one on each line. Copied.
void h2_crash_set_mod_list(const char *text);
// The Lua mod and the place that ran last. Cheap; call it often. Either can be NULL.
void h2_crash_note_lua(const char *mod, const char *where);
// Adds macOS version, CPU and model lines to out. Returns the length.
size_t h2_crash_system_info(char *out, size_t cap);

// Installs the signal handlers, the alternate signal stack (for the calling thread) and the image table.
// Returns the number of signals with our handler.
int h2_crash_install(void);
// If another handler replaced ours (for example, the game's Backtrace.framework), install ours again on top and
// pass crashes on to it. Returns the number of handlers installed again. Also updates the UTC offset.
int h2_crash_check_handlers(void);

// ---- Events that are not signals. Not signal-safe. ----

// kind: for example "C++ exception", "Lua panic", "Stop". details can be NULL (for example, a Lua traceback).
// Writes the report, or, if this process already has one, adds one line to it. Returns 1 if it wrote something.
int h2_crash_report_event(const char *kind, const char *message, const char *details);
// The path of this process's report, or NULL if there is none yet.
const char *h2_crash_report_path(void);

// ---- C++ (src/core/crash_terminate.cpp) ----

// Sets a std::terminate handler that writes a report, then calls the previous handler.
void h2_crash_install_terminate(void);
// Sets it again if something replaced it.
void h2_crash_check_terminate(void);

// ---- For tests ----

size_t h2_crash_format_hex(char *out, unsigned long long value, int min_digits);
size_t h2_crash_format_dec(char *out, long long value);
// crash-YYYYMMDD-HHMMSS-<pid>.txt, or with -<suffix> when suffix > 0. Returns the length, or 0 if cap is too small.
size_t h2_crash_format_name(char *out, size_t cap, time_t when, long utc_offset, pid_t pid, int suffix);
int h2_crash_name_recognized(const char *name);
// Fixes the time, the UTC offset and the pid used in the name. pid 0 means the real pid.
void h2_crash_set_identity_for_tests(time_t when, long utc_offset, pid_t pid);
void h2_crash_set_limit_for_tests(size_t max_bytes);

#ifdef __cplusplus
}
#endif
