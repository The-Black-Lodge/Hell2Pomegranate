// Throwaway probe for ticket 09: proves our dylib loads inside Hades II and the game keeps running.
// Logs to ~/Library/Logs/h2macos/probe.log
#include <dispatch/dispatch.h>
#include <errno.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static FILE *g_log;

static void logf_(const char *fmt, ...) {
	if (!g_log) return;
	struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
	struct tm tm; localtime_r(&ts.tv_sec, &tm);
	fprintf(g_log, "%02d:%02d:%02d.%03ld [pid %d] ", tm.tm_hour, tm.tm_min, tm.tm_sec, ts.tv_nsec / 1000000, getpid());
	va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
	fputc('\n', g_log); fflush(g_log);
}

static void on_signal(int sig) {
	// Not strictly async-signal-safe; good enough for a throwaway probe.
	logf_("CRASH: signal %d (%s)", sig, strsignal(sig));
	signal(sig, SIG_DFL);
	raise(sig);
}

static void on_exit_(void) { logf_("process exiting normally (atexit)"); }

extern char **environ;

// Mirror the game's stdout/stderr into the log so the console shows game output too.
static void redirect_std_streams(const char *log_path) {
	int fd = open(log_path, O_WRONLY | O_APPEND | O_CREAT, 0644);
	if (fd < 0) return;
	fflush(stdout); fflush(stderr);
	dup2(fd, STDOUT_FILENO);
	dup2(fd, STDERR_FILENO);
	close(fd);
	setvbuf(stdout, NULL, _IOLBF, 0);
	setvbuf(stderr, NULL, _IONBF, 0);
}

// Reads [Logging] "Console Enabled" (same name and default as ReturnOfModdingBase, logger.cpp:57)
// from a BepInEx-style .cfg, writing the default file if it doesn't exist. Location is provisional.
static int console_enabled(void) {
	const char *home = getenv("HOME");
	char dir[1100], cfg[1200];
	snprintf(dir, sizeof dir, "%s/Library/Application Support/h2macos", home ? home : "/tmp");
	mkdir(dir, 0755);
	strncat(dir, "/config", sizeof dir - strlen(dir) - 1);
	mkdir(dir, 0755);
	snprintf(cfg, sizeof cfg, "%s/h2macos.cfg", dir);
	FILE *f = fopen(cfg, "r");
	if (!f) {
		f = fopen(cfg, "w");
		if (f) {
			fputs("[Logging]\n\n## Enables showing a console for log output.\n# Setting type: Boolean\n# Default value: true\nConsole Enabled = true\n", f);
			fclose(f);
		}
		logf_("config: wrote defaults to %s", cfg);
		return 1;
	}
	char line[512], section[128] = "";
	int enabled = 1;
	while (fgets(line, sizeof line, f)) {
		char *p = line; while (*p == ' ' || *p == '\t') p++;
		if (*p == '[') { sscanf(p, "[%127[^]]", section); continue; }
		if (strcmp(section, "Logging") == 0 && strncmp(p, "Console Enabled", 15) == 0) {
			char *eq = strchr(p, '=');
			if (eq) { eq++; while (*eq == ' ') eq++; enabled = strncasecmp(eq, "false", 5) != 0; }
		}
	}
	fclose(f);
	logf_("config: Console Enabled = %s (%s)", enabled ? "true" : "false", cfg);
	return enabled;
}

// Open a Terminal window that follows the log for as long as the game runs.
static void open_console(const char *dir, const char *log_path) {
	if (!console_enabled()) return;

	char script[1100];
	snprintf(script, sizeof script, "%s/console.command", dir);
	FILE *f = fopen(script, "w");
	if (!f) { logf_("console: could not write %s", script); return; }
	fprintf(f,
		"#!/bin/bash\n"
		"printf '\\033]0;h2macos console\\007'\n"
		"GAME_PID=%d\n"
		"tail -n +1 -F \"%s\" &\n"
		"TAIL=$!\n"
		"while kill -0 \"$GAME_PID\" 2>/dev/null; do sleep 1; done\n"
		"sleep 1; kill \"$TAIL\" 2>/dev/null\n"
		"echo; echo '[h2macos] Hades II exited.'\n"
		"exit 0\n",
		getpid(), log_path);
	fclose(f);
	chmod(script, 0755);

	pid_t pid;
	char *argv[] = {"/usr/bin/open", "-a", "Terminal", script, NULL};
	int rc = posix_spawn(&pid, argv[0], NULL, NULL, argv, environ);
	logf_("console: open Terminal -> %s", rc == 0 ? "spawned" : strerror(rc));
}

__attribute__((constructor)) static void h2macos_probe_init(void) {
	const char *home = getenv("HOME");
	char dir[1024], path[1100];
	snprintf(dir, sizeof dir, "%s/Library/Logs/h2macos", home ? home : "/tmp");
	mkdir(dir, 0755);
	snprintf(path, sizeof path, "%s/probe.log", dir);
	g_log = fopen(path, "a");
	redirect_std_streams(path);

	char exe[2048]; uint32_t sz = sizeof exe;
	if (_NSGetExecutablePath(exe, &sz) != 0) strcpy(exe, "?");
	logf_("==== h2macos probe constructor running ====");
	logf_("executable: %s", exe);
	logf_("arch: %s", 
#if defined(__arm64__)
		"arm64"
#else
		"other"
#endif
	);
	const char *dil = getenv("DYLD_INSERT_LIBRARIES");
	logf_("DYLD_INSERT_LIBRARIES=%s", dil ? dil : "(unset)");
	logf_("images loaded so far: %u", _dyld_image_count());

	// Hooking research predicts MAP_JIT fails without com.apple.security.cs.allow-jit.
	void *jit = mmap(NULL, 16384, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
	logf_("MAP_JIT mmap: %s", jit == MAP_FAILED ? strerror(errno) : "succeeded");
	if (jit != MAP_FAILED) munmap(jit, 16384);
	// allow-unsigned-executable-memory should allow plain RWX/RX anonymous memory.
	void *rx = mmap(NULL, 16384, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	int prot_rc = rx == MAP_FAILED ? -1 : mprotect(rx, 16384, PROT_READ | PROT_EXEC);
	logf_("anon RW->RX mprotect: %s", prot_rc == 0 ? "succeeded" : strerror(errno));

	int sigs[] = {SIGSEGV, SIGBUS, SIGILL, SIGABRT, SIGFPE, SIGTRAP};
	for (unsigned i = 0; i < sizeof sigs / sizeof *sigs; i++) signal(sigs[i], on_signal);
	atexit(on_exit_);

	// Heartbeats prove the game got past launch and its main run loop is alive.
	int marks[] = {5, 15, 60};
	for (unsigned i = 0; i < 3; i++) {
		int s = marks[i];
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)s * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
			logf_("heartbeat: main queue alive at +%ds, %u images loaded", s, _dyld_image_count());
		});
	}
	open_console(dir, path);
	logf_("constructor done");
}
