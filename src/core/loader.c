// Overlay prototype (ticket 11): proxy loader + frida-gum hooks on game code and SDL.
// Grew out of prototypes/09-injection/probe.c.
#include "frida-gum.h"
#include "console.h"
// Logs to ~/Library/Logs/Hell2Pomegranate/probe-*.log (probe.log points at the current file)
#include "mod_state.h"
#include "probe_log.h"
#include "crash_report.h"
#include "version.h"
#ifndef H2_GIT_COMMIT
#define H2_GIT_COMMIT "unknown"
#endif
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>

// So `strings` can show the version without starting the game.
__attribute__((used)) static const char hell2pomegranate_version_stamp[] = "hell2pomegranate-version:" HELL2POMEGRANATE_VERSION;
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
#include <pthread.h>

static FILE *g_logfile;

void logf_(const char *fmt, ...) {
	if (!g_logfile) return;
	h2_probe_log_lock();
	struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
	struct tm tm; localtime_r(&ts.tv_sec, &tm);
	fprintf(g_logfile, "%02d:%02d:%02d.%03ld [pid %d] ", tm.tm_hour, tm.tm_min, tm.tm_sec, ts.tv_nsec / 1000000, getpid());
	va_list ap; va_start(ap, fmt); vfprintf(g_logfile, fmt, ap); va_end(ap);
	fputc('\n', g_logfile); fflush(g_logfile);
	h2_probe_log_unlock();
}

// Flush the open log, then trim that same file. The lock keeps logf_ out of the trim.
static void trim_open_log(const char *path) {
	if (!path) return;
	h2_probe_log_lock();
	if (g_logfile) fflush(g_logfile);
	fflush(stdout);
	fflush(stderr);
	(void)h2_probe_log_trim(path, H2_PROBE_MAX_ONE, H2_PROBE_HEAD, H2_PROBE_TAIL);
	h2_probe_log_unlock();
}

// Crash reports (#81). Another crash handler (for example, the game's Backtrace.framework) can replace ours after
// this constructor, so the hooks below check again at the main points of startup.
static void check_crash_handlers(const char *when) {
	int n = h2_crash_check_handlers();
	h2_crash_check_terminate();
	if (n) logf_("crash report: %d signal handlers were replaced before %s. They are installed again.", n, when);
}

static void cf_text(CFStringRef key, char *out, size_t cap) {
	snprintf(out, cap, "unknown");
	CFBundleRef bundle = CFBundleGetMainBundle();
	CFTypeRef value = bundle ? CFBundleGetValueForInfoDictionaryKey(bundle, key) : NULL;
	if (value && CFGetTypeID(value) == CFStringGetTypeID())
		CFStringGetCString((CFStringRef)value, out, (CFIndex)cap, kCFStringEncodingUTF8);
}

static void install_crash_reports(const char *home, const char *log_dir, const char *log_path, const char *exe) {
	char *mod_root = h2_format("%s/Library/Application Support/Hell2Pomegranate", home);
	char *mod_log = h2_format("%s/Library/Application Support/Hell2Pomegranate/LogOutput.log", home);
	h2_crash_set_folders(mod_root, log_dir);
	h2_crash_set_logs(mod_log, log_path);

	char game_version[64], game_build[64], system[512];
	cf_text(CFSTR("CFBundleShortVersionString"), game_version, sizeof game_version);
	cf_text(CFSTR("CFBundleVersion"), game_build, sizeof game_build);
	h2_crash_system_info(system, sizeof system);
	char *header = h2_format("Hell2Pomegranate: %s (commit %s)\nGame: %s (build %s)\n%sExecutable: %s\n",
		HELL2POMEGRANATE_VERSION, H2_GIT_COMMIT, game_version, game_build, system, exe ? exe : "unknown");
	if (header) h2_crash_set_header(header);

	int n = h2_crash_install();
	h2_crash_install_terminate();
	logf_("crash report: %d signal handlers installed. Reports go in %s", n, mod_root ? mod_root : "the mod folder");
	free(mod_root);
	free(mod_log);
	free(header);
}

static void on_exit_(void) { logf_("process exiting normally (atexit)"); }

extern char **environ;

// Mirror the game's stdout/stderr into the log so the console shows game output too.
static void redirect_std_streams(const char *log_path) {
	// O_NOFOLLOW: if this is a link, don't write to the file that it points to.
	int fd = open(log_path, O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW, 0644);
	if (fd < 0) return;
	fflush(stdout); fflush(stderr);
	dup2(fd, STDOUT_FILENO);
	dup2(fd, STDERR_FILENO);
	close(fd);
	setvbuf(stdout, NULL, _IOLBF, 0);
	setvbuf(stderr, NULL, _IONBF, 0);
}

// Reads [Logging] "Console Enabled" from the general config that the borrowed logger binds the same key in
// (ReturnOfModdingBase logger.cpp:57; file name per ADR 0003). The console starts before that config exists, so a
// missing file or key means the default, true.
static int console_enabled(void) {
	const char *home = getenv("HOME");
	char *cfg = h2_format("%s/Library/Application Support/Hell2Pomegranate/config/Hell2Pomegranate-General.cfg", home ? home : "/tmp");
	FILE *f = cfg ? fopen(cfg, "r") : NULL;
	if (!f) {
		logf_("config: cannot open %s (%s), Console Enabled = true", cfg ? cfg : "the settings file", strerror(errno));
		free(cfg);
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
	free(cfg);
	return enabled;
}

// Saves a whole file, or logs why it can't.
static int save_text(const char *path, const char *text) {
	// O_NOFOLLOW: if this is a link, don't replace the file that it points to.
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644);
	FILE *f = fd < 0 ? NULL : fdopen(fd, "w");
	if (!f) { logf_("console: cannot write %s: %s", path, strerror(errno)); return 0; }
	int ok = fputs(text, f) >= 0;
	if (fclose(f) != 0) ok = 0;
	if (!ok) logf_("console: cannot write %s: %s", path, strerror(errno));
	return ok;
}

// Open a Terminal window that follows the log for as long as the game runs. If it can't, the game still starts.
static void open_console(const char *dir, const char *log_path) {
	if (!console_enabled()) return;

	char *script = h2_format("%s/console.command", dir);
	char *settings = h2_format("%s/hell2pomegranate-console.terminal", dir);
	char *script_text = h2_console_script(log_path, getpid());
	char *settings_text = script ? h2_console_settings(script) : NULL;
	if (!script || !settings || !script_text || !settings_text) {
		logf_("console: cannot open. The log folder path is not safe, or there is not enough memory.");
	} else if (save_text(script, script_text) && save_text(settings, settings_text)) {
		if (chmod(script, 0755) != 0) {
			logf_("console: cannot run %s: %s", script, strerror(errno));
		} else {
			pid_t pid;
			char *argv[] = {"/usr/bin/open", settings, NULL};
			int rc = posix_spawn(&pid, argv[0], NULL, NULL, argv, environ);
			logf_("console: open Terminal: %s", rc == 0 ? "started" : strerror(rc));
		}
	}
	free(script);
	free(settings);
	free(script_text);
	free(settings_text);
}

// ---- frida-gum hooks ----
#include "overlay.h"

static GumInterceptor *g_interceptor;
static volatile long g_frames;

static void on_app_update_enter(GumInvocationContext *ic, gpointer user_data) {
	(void)ic; (void)user_data;
	long n = __atomic_add_fetch(&g_frames, 1, __ATOMIC_RELAXED);
	h2_overlay_app_tick();
	if (n == 1) {
		logf_("hook: first sgg::App::Update (thread %p)", (void *)pthread_self());
		check_crash_handlers("the first sgg::App::Update");
	}
}

// sgg::ScriptManager::Update is inlined into sgg::World::Update(float) on Mac. The inlined block
// (0x10025c1a8 in build 1.143476: drain ScriptActions, then call the sLuaUpdate Lua function) runs on every
// path through World::Update except its first early return, `if (!(world->byte0 & 1)) return;`, and is
// itself gated on ScriptManager::LuaInterface (the lua_State*) being non-null. So this guard on entry fires
// on exactly the frames where Hell2Modding's ScriptManager::Update detour would (src/gui/renderer.cpp:341-348).
static void **g_lua_interface; // &sgg::ScriptManager::LuaInterface
static volatile long g_world_updates;

// A replacement, not a call listener: frida guards a thread while it runs listener callbacks, and calls made there to
// any function Hell2Pomegranate replaces go to the game's original instead. Mods' ImGui callbacks run in this frame, so as a
// listener they'd miss every Hell2Pomegranate hook (rom.data.get_hash_guid_from_string answered from the game's small string
// table, #30).
typedef void (*World_Update_fn)(void *world, float elapsed);
static World_Update_fn orig_World_Update;

static void hook_World_Update(void *world_ptr, float elapsed) {
	const uint8_t *world = world_ptr;
	// LuaInterface must be found and non-null. A missing symbol must not skip that check.
	if (world && (world[0] & 1) && g_lua_interface && *g_lua_interface) {
		long n = __atomic_add_fetch(&g_world_updates, 1, __ATOMIC_RELAXED);
		if (n == 1) {
			logf_("hook: first script-running sgg::World::Update (thread %p, lua_State %p)", (void *)pthread_self(),
				g_lua_interface ? *g_lua_interface : NULL);
			check_crash_handlers("the first sgg::World::Update");
		}
		h2_overlay_build_frame();
	}
	orig_World_Update(world_ptr, elapsed);
}

// The borrowed C++ layer has global objects with dynamic initialisers, which dyld runs after this file's
// constructor. So the Lua layer boots on entry to the game's main(): after every initialiser, before the game
// reaches sgg::ScriptManager::InitLua.
static void on_main_enter(GumInvocationContext *ic, gpointer user_data) {
	(void)ic; (void)user_data;
	static int booted;
	if (booted++) return;
	logf_("hook: main() entered, booting the Lua layer");
	check_crash_handlers("main()");
	h2_rom_boot();
}

typedef int (*SDL_PollEvent_fn)(void *event);
static SDL_PollEvent_fn orig_SDL_PollEvent;
static volatile long g_events;

static int hook_SDL_PollEvent(void *event) {
	for (;;) {
		int r = orig_SDL_PollEvent(event);
		if (r != 1 || !event) return r;
		long n = __atomic_add_fetch(&g_events, 1, __ATOMIC_RELAXED);
		if (n <= 3) logf_("hook: SDL_PollEvent #%ld type=0x%x", n, *(uint32_t *)event);
		if (!h2_overlay_filter_event(event)) return r; // otherwise ImGui consumed it; fetch the next one
	}
}

typedef uint32_t (*SDL_GetMouseState_fn)(int *x, int *y);
static SDL_GetMouseState_fn orig_SDL_GetMouseState;
static uint32_t hook_SDL_GetMouseState(int *x, int *y) {
	uint32_t b = orig_SDL_GetMouseState(x, y);
	return h2_overlay_hide_mouse_buttons() ? 0 : b;
}

// Local (non-exported) symbols, by mangled name; frida-gum may or may not want the leading underscore.
static GumAddress find_sym(GumModule *m, const char *mangled) {
	GumAddress a = gum_module_find_symbol_by_name(m, mangled);
	if (!a) {
		char buf[256];
		snprintf(buf, sizeof buf, "_%s", mangled);
		a = gum_module_find_symbol_by_name(m, buf);
	}
	return a;
}

static void install_hooks(void) {
	gum_init_embedded();
	g_interceptor = gum_interceptor_obtain();

	GumModule *main_mod = gum_process_get_main_module();
	GumAddress app_update = find_sym(main_mod, "_ZN3sgg3App6UpdateEf");
	logf_("symbol sgg::App::Update -> %p (unslid 0x100320428)", (void *)app_update);

	GumAddress world_update = find_sym(main_mod, "_ZN3sgg5World6UpdateEf");
	GumAddress lua_iface = find_sym(main_mod, "_ZN3sgg13ScriptManager12LuaInterfaceE");
	g_lua_interface = (void **)GSIZE_TO_POINTER(lua_iface);
	logf_("symbol sgg::World::Update -> %p (unslid 0x100259544), sgg::ScriptManager::LuaInterface -> %p (unslid 0x10602b648)",
		(void *)world_update, (void *)lua_iface);

	GumAddress game_main = find_sym(main_mod, "main");
	logf_("symbol main -> %p (unslid 0x1003637f4)", (void *)game_main);

	GumModule *sdl = gum_process_find_module_by_name("SDL2");
	GumAddress poll = sdl ? gum_module_find_export_by_name(sdl, "SDL_PollEvent") : 0;
	logf_("export SDL_PollEvent -> %p (SDL2 module %s)", (void *)poll, sdl ? "found" : "NOT found");

	gum_interceptor_begin_transaction(g_interceptor);
	if (app_update) {
		GumInvocationListener *l = gum_make_call_listener(on_app_update_enter, NULL, NULL, NULL);
		GumAttachReturn ar = gum_interceptor_attach(g_interceptor, GSIZE_TO_POINTER(app_update), l, NULL);
		logf_("attach sgg::App::Update: %s", ar == GUM_ATTACH_OK ? "OK" : "FAILED");
	}
	if (game_main) {
		GumInvocationListener *l = gum_make_call_listener(on_main_enter, NULL, NULL, NULL);
		GumAttachReturn ar = gum_interceptor_attach(g_interceptor, GSIZE_TO_POINTER(game_main), l, NULL);
		logf_("attach main: %s", ar == GUM_ATTACH_OK ? "OK" : "FAILED");
	}
	if (world_update) {
		GumReplaceReturn rr = gum_interceptor_replace(g_interceptor, GSIZE_TO_POINTER(world_update), hook_World_Update, (gpointer *)&orig_World_Update, NULL);
		const int ok = rr == GUM_REPLACE_OK;
		logf_("replace sgg::World::Update: %s", ok ? "OK" : "FAILED");
		h2_note_required_hook("World::Update", ok);
	} else {
		logf_("replace sgg::World::Update: FAILED");
		h2_note_required_hook("World::Update", 0);
	}
	if (poll) {
		GumReplaceReturn rr = gum_interceptor_replace(g_interceptor, GSIZE_TO_POINTER(poll), hook_SDL_PollEvent, (gpointer *)&orig_SDL_PollEvent, NULL);
		logf_("replace SDL_PollEvent: %s", rr == GUM_REPLACE_OK ? "OK" : "FAILED");
	}
	GumAddress gms = sdl ? gum_module_find_export_by_name(sdl, "SDL_GetMouseState") : 0;
	if (gms) {
		GumReplaceReturn rr = gum_interceptor_replace(g_interceptor, GSIZE_TO_POINTER(gms), hook_SDL_GetMouseState, (gpointer *)&orig_SDL_GetMouseState, NULL);
		logf_("replace SDL_GetMouseState: %s", rr == GUM_REPLACE_OK ? "OK" : "FAILED");
	}
	gum_interceptor_end_transaction(g_interceptor);
	logf_("hooks committed");
}

__attribute__((constructor)) static void hell2pomegranate_probe_init(void) {
	const char *home = getenv("HOME");
	// If the log can't be used, the game still starts, without the log and console. The standard error stream is the
	// only place left to say so.
	char *dir = h2_format("%s/Library/Logs/Hell2Pomegranate", home ? home : "/tmp");
	char *path = dir ? h2_probe_log_begin(dir, getpid(), time(NULL)) : NULL;
	g_logfile = path ? fopen(path, "a") : NULL;
	if (g_logfile) redirect_std_streams(path);
	else fprintf(stderr, "Hell2Pomegranate: cannot open the log %s: %s\n", path ? path : "", strerror(errno));

	// The first call gives the size that the path needs.
	uint32_t sz = 0;
	_NSGetExecutablePath(NULL, &sz);
	char *exe = malloc(sz + 1);
	if (exe && _NSGetExecutablePath(exe, &sz) != 0) { free(exe); exe = NULL; }
	logf_("==== Hell2Pomegranate loader %s (commit %s) ====", HELL2POMEGRANATE_VERSION, H2_GIT_COMMIT);
	logf_("executable: %s", exe ? exe : "cannot read the path");
	// First, so that a crash in the rest of startup also makes a report.
	install_crash_reports(home ? home : "/tmp", dir ? dir : "", path, exe);
	free(exe);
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

	atexit(on_exit_);

	// Heartbeats prove the game got past launch and its main run loop is alive.
	int marks[] = {5, 15, 60};
	for (unsigned i = 0; i < 3; i++) {
		int s = marks[i];
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)s * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
			logf_("heartbeat: main queue alive at +%ds, %u images loaded", s, _dyld_image_count());
			check_crash_handlers("a heartbeat");
			if (path && h2_probe_log_trim_due(s)) trim_open_log(path);
		});
	}
	// After the early heartbeats, keep trimming for the whole session.
	if (path) {
		static char *trim_path;
		static int trim_seconds;
		static dispatch_source_t trim_timer;
		trim_path = path;
		trim_timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
		if (trim_timer) {
			dispatch_source_set_timer(trim_timer,
				dispatch_time(DISPATCH_TIME_NOW, (int64_t)60 * NSEC_PER_SEC),
				(uint64_t)60 * NSEC_PER_SEC, NSEC_PER_SEC);
			dispatch_source_set_event_handler(trim_timer, ^{
				trim_seconds += 60;
				if (h2_probe_log_trim_due(trim_seconds)) trim_open_log(trim_path);
			});
			dispatch_resume(trim_timer);
		}
	}
	if (g_logfile) open_console(dir, path);
	if (path) trim_open_log(path);
	free(dir);
	// Keep path for heartbeat trims; leak a few bytes for the process lifetime.
	install_hooks(); // the Lua layer boots later, on entry to main() (see on_main_enter)
	logf_("constructor done");
}
