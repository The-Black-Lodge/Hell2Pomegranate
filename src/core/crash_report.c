// Crash reports (#81). See crash_report.h.
//
// Rules for the code that runs in the signal handler (on_crash_signal and all it calls): only async-signal-safe
// system calls (open, openat, read, write, lseek, fsync, close, sigaction, raise, nanosleep, clock_gettime), our own
// number formatting, and memory that was allocated before the crash. No malloc, no printf, no locks. Memory that can
// be bad (the stack) is read with vm_read_overwrite, which fails instead of faulting.
#include "crash_report.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <mach/mach.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/ucontext.h>
#include <unistd.h>

// ---- State set up before a crash ----

static char g_report_dir[1024];
static char g_fallback_dir[1024];
static char g_mod_log[1024];
static char g_startup_log[1024];
static char g_header[4096];

// Two copies, so the handler never reads one that is half written. The index says which one is complete.
static char g_mod_list[2][32 * 1024];
static _Atomic int g_mod_list_index;
static _Atomic int g_mod_list_set;
static char g_lua_note[2][512];
static _Atomic int g_lua_note_index;

static _Atomic long g_utc_offset;
static time_t g_test_time;
static long g_test_offset;
static pid_t g_test_pid;
static size_t g_limit = H2_CRASH_MAX_REPORT;

// 0: no report yet. 1: a report is being written. 2: written (or it could not be written).
static _Atomic int g_state;
static _Atomic uint64_t g_writer_thread;
static char g_report_path[2200];
static _Atomic int g_report_path_set;

static const int k_signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT};
#define H2_CRASH_SIGNAL_COUNT (sizeof k_signals / sizeof k_signals[0])
static struct sigaction g_previous[NSIG];
static volatile sig_atomic_t g_passing_on[NSIG];
static void on_crash_signal(int sig, siginfo_t *info, void *context);

// ---- Loaded images, recorded as dyld loads them ----

#define H2_CRASH_MAX_IMAGES 1536
typedef struct {
	uintptr_t header;
	intptr_t slide;
	uintptr_t text_start, text_end;
	const struct nlist_64 *syms;
	uint32_t nsyms;
	const char *strs;
	uint32_t strsize;
	uint8_t uuid[16];
	int has_uuid;
	_Atomic int removed;
	char path[256];
} image_t;
static image_t g_images[H2_CRASH_MAX_IMAGES];
static _Atomic int g_image_count;
static _Atomic int g_images_dropped;
static uintptr_t g_main_header;

static void copy_text(char *dst, size_t cap, const char *src) {
	if (!cap) return;
	size_t n = src ? strlen(src) : 0;
	if (n >= cap) n = cap - 1;
	if (n) memcpy(dst, src, n);
	dst[n] = 0;
}

static void on_add_image(const struct mach_header *mh, intptr_t slide) {
	if (!mh || mh->magic != MH_MAGIC_64) return;
	int n = atomic_load(&g_image_count);
	for (int i = 0; i < n; i++)
		if (g_images[i].header == (uintptr_t)mh) { atomic_store(&g_images[i].removed, 0); return; }
	if (n >= H2_CRASH_MAX_IMAGES) { atomic_fetch_add(&g_images_dropped, 1); return; }

	image_t *img = &g_images[n];
	memset(img, 0, sizeof *img);
	img->header = (uintptr_t)mh;
	img->slide = slide;
	const struct mach_header_64 *h = (const struct mach_header_64 *)mh;
	const uint8_t *cmd = (const uint8_t *)(h + 1);
	uint64_t le_vmaddr = 0, le_vmsize = 0, le_fileoff = 0;
	int have_le = 0;
	const struct symtab_command *symtab = NULL;
	for (uint32_t i = 0; i < h->ncmds; i++) {
		const struct load_command *lc = (const struct load_command *)cmd;
		if (lc->cmdsize < sizeof *lc) break;
		if (lc->cmd == LC_SEGMENT_64) {
			const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
			if (strncmp(seg->segname, "__TEXT", 16) == 0) {
				img->text_start = (uintptr_t)(seg->vmaddr + slide);
				img->text_end = img->text_start + (uintptr_t)seg->vmsize;
			} else if (strncmp(seg->segname, "__LINKEDIT", 16) == 0) {
				le_vmaddr = seg->vmaddr; le_vmsize = seg->vmsize; le_fileoff = seg->fileoff;
				have_le = 1;
			}
		} else if (lc->cmd == LC_SYMTAB) {
			symtab = (const struct symtab_command *)lc;
		} else if (lc->cmd == LC_UUID) {
			memcpy(img->uuid, ((const struct uuid_command *)lc)->uuid, 16);
			img->has_uuid = 1;
		}
		cmd += lc->cmdsize;
	}
	// The symbol table is in __LINKEDIT. Use it only if all of it is inside that segment.
	if (symtab && have_le) {
		uintptr_t le_start = (uintptr_t)(le_vmaddr + slide), le_end = le_start + (uintptr_t)le_vmsize;
		uintptr_t base = (uintptr_t)(le_vmaddr + slide - le_fileoff);
		uintptr_t syms = base + symtab->symoff, strs = base + symtab->stroff;
		uintptr_t syms_end = syms + (uintptr_t)symtab->nsyms * sizeof(struct nlist_64);
		if (syms >= le_start && syms_end <= le_end && strs >= le_start && strs + symtab->strsize <= le_end) {
			img->syms = (const struct nlist_64 *)syms;
			img->nsyms = symtab->nsyms;
			img->strs = (const char *)strs;
			img->strsize = symtab->strsize;
		}
	}
	Dl_info info;
	if (dladdr(mh, &info) && info.dli_fname) copy_text(img->path, sizeof img->path, info.dli_fname);
	// Publish the entry after it is complete.
	atomic_store(&g_image_count, n + 1);
}

static void on_remove_image(const struct mach_header *mh, intptr_t slide) {
	(void)slide;
	int n = atomic_load(&g_image_count);
	for (int i = 0; i < n; i++)
		if (g_images[i].header == (uintptr_t)mh) atomic_store(&g_images[i].removed, 1);
}

static const image_t *image_for(uintptr_t addr) {
	int n = atomic_load(&g_image_count);
	for (int i = 0; i < n; i++) {
		const image_t *img = &g_images[i];
		if (!atomic_load(&img->removed) && addr >= img->text_start && addr < img->text_end) return img;
	}
	return NULL;
}

static const char *base_name(const char *path) {
	const char *b = path;
	for (const char *p = path; *p; p++) if (*p == '/') b = p + 1;
	return b;
}

// The nearest symbol at or before addr. Reads only the image's own symbol table, which dyld mapped.
static const char *symbol_for(const image_t *img, uintptr_t addr, uintptr_t *start) {
	if (!img || !img->syms) return NULL;
	const char *best = NULL;
	uintptr_t best_addr = 0;
	for (uint32_t i = 0; i < img->nsyms; i++) {
		const struct nlist_64 *s = &img->syms[i];
		if (s->n_type & N_STAB) continue;
		if ((s->n_type & N_TYPE) != N_SECT) continue;
		uintptr_t a = (uintptr_t)(s->n_value + img->slide);
		if (a > addr || a < best_addr || s->n_un.n_strx == 0 || s->n_un.n_strx >= img->strsize) continue;
		best_addr = a;
		best = img->strs + s->n_un.n_strx;
	}
	if (best) *start = best_addr;
	return best;
}

// ---- Number and name formatting (signal-safe) ----

size_t h2_crash_format_hex(char *out, unsigned long long value, int min_digits) {
	char tmp[16];
	int n = 0;
	do { tmp[n++] = "0123456789abcdef"[value & 0xf]; value >>= 4; } while (value && n < 16);
	while (n < min_digits && n < 16) tmp[n++] = '0';
	size_t len = 0;
	out[len++] = '0'; out[len++] = 'x';
	while (n) out[len++] = tmp[--n];
	out[len] = 0;
	return len;
}

size_t h2_crash_format_dec(char *out, long long value) {
	char tmp[24];
	int n = 0;
	unsigned long long v = value < 0 ? 0ULL - (unsigned long long)value : (unsigned long long)value;
	do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	size_t len = 0;
	if (value < 0) out[len++] = '-';
	while (n) out[len++] = tmp[--n];
	out[len] = 0;
	return len;
}

static size_t put_digits(char *out, unsigned value, int width) {
	for (int i = width - 1; i >= 0; i--) { out[i] = (char)('0' + value % 10); value /= 10; }
	return (size_t)width;
}

// Days since 1970-01-01 to a date (Howard Hinnant's civil_from_days).
static void civil_from_days(long long z, long long *y, unsigned *m, unsigned *d) {
	z += 719468;
	long long era = (z >= 0 ? z : z - 146096) / 146097;
	unsigned doe = (unsigned)(z - era * 146097);
	unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	unsigned mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = (long long)yoe + era * 400 + (*m <= 2);
}

typedef struct { long long year; unsigned mon, day, hour, min, sec; } civil_t;

static civil_t to_civil(time_t when, long utc_offset) {
	long long local = (long long)when + utc_offset;
	long long days = local >= 0 ? local / 86400 : -((-local + 86399) / 86400);
	long long secs = local - days * 86400;
	civil_t c;
	civil_from_days(days, &c.year, &c.mon, &c.day);
	c.hour = (unsigned)(secs / 3600); c.min = (unsigned)(secs / 60 % 60); c.sec = (unsigned)(secs % 60);
	return c;
}

size_t h2_crash_format_name(char *out, size_t cap, time_t when, long utc_offset, pid_t pid, int suffix) {
	char tmp[96];
	size_t n = 0;
	civil_t c = to_civil(when, utc_offset);
	if (c.year < 0 || c.year > 9999) c.year = 0;
	memcpy(tmp, "crash-", 6); n = 6;
	n += put_digits(tmp + n, (unsigned)c.year, 4);
	n += put_digits(tmp + n, c.mon, 2);
	n += put_digits(tmp + n, c.day, 2);
	tmp[n++] = '-';
	n += put_digits(tmp + n, c.hour, 2);
	n += put_digits(tmp + n, c.min, 2);
	n += put_digits(tmp + n, c.sec, 2);
	tmp[n++] = '-';
	n += h2_crash_format_dec(tmp + n, (long long)pid);
	if (suffix > 0) { tmp[n++] = '-'; n += h2_crash_format_dec(tmp + n, suffix); }
	memcpy(tmp + n, ".txt", 4); n += 4;
	if (n + 1 > cap) return 0;
	memcpy(out, tmp, n);
	out[n] = 0;
	return n;
}

static int all_digits(const char *s, size_t n) {
	for (size_t i = 0; i < n; i++) if (s[i] < '0' || s[i] > '9') return 0;
	return n > 0;
}

int h2_crash_name_recognized(const char *name) {
	if (!name) return 0;
	size_t len = strlen(name);
	// crash-YYYYMMDD-HHMMSS-<pid>[-<n>].txt
	if (len < 27 || strncmp(name, "crash-", 6) != 0 || strcmp(name + len - 4, ".txt") != 0) return 0;
	if (!all_digits(name + 6, 8) || name[14] != '-' || !all_digits(name + 15, 6) || name[21] != '-') return 0;
	const char *p = name + 22, *end = name + len - 4;
	const char *dash = memchr(p, '-', (size_t)(end - p));
	if (!dash) return all_digits(p, (size_t)(end - p)) && end - p <= 10;
	return all_digits(p, (size_t)(dash - p)) && dash - p <= 10 && all_digits(dash + 1, (size_t)(end - dash - 1)) &&
		end - dash - 1 <= 2;
}

void h2_crash_set_identity_for_tests(time_t when, long utc_offset, pid_t pid) {
	g_test_time = when;
	g_test_offset = utc_offset;
	g_test_pid = pid;
}

void h2_crash_set_limit_for_tests(size_t max_bytes) { g_limit = max_bytes; }

// ---- Output with a size limit (signal-safe) ----

typedef struct {
	int fd;
	size_t total, limit;
	int truncated;
	size_t len;
	char buf[2048];
} out_t;

static void write_all(int fd, const char *s, size_t n) {
	while (n) {
		ssize_t w = write(fd, s, n);
		if (w < 0) { if (errno == EINTR) continue; return; }
		s += w; n -= (size_t)w;
	}
}

static void out_flush(out_t *o) {
	write_all(o->fd, o->buf, o->len);
	o->len = 0;
}

static const char k_limit_note[] = "\n[The report is at its size limit. The rest is not included.]\n";

static void out_mem(out_t *o, const char *s, size_t n) {
	if (o->truncated) return;
	size_t reserve = sizeof k_limit_note - 1;
	size_t room = o->limit > o->total + reserve ? o->limit - o->total - reserve : 0;
	int cut = 0;
	if (n > room) { n = room; cut = 1; }
	o->total += n;
	while (n) {
		size_t space = sizeof o->buf - o->len;
		size_t c = n < space ? n : space;
		memcpy(o->buf + o->len, s, c);
		o->len += c; s += c; n -= c;
		if (o->len == sizeof o->buf) out_flush(o);
	}
	if (cut) {
		o->truncated = 1;
		out_flush(o);
		write_all(o->fd, k_limit_note, reserve);
		o->total += reserve;
	}
}

static void out_str(out_t *o, const char *s) { if (s) out_mem(o, s, strlen(s)); }
static void out_hex(out_t *o, unsigned long long v, int digits) { char b[24]; out_mem(o, b, h2_crash_format_hex(b, v, digits)); }
static void out_dec(out_t *o, long long v) { char b[24]; out_mem(o, b, h2_crash_format_dec(b, v)); }

static void out_pad(out_t *o, size_t used, size_t width) {
	while (used++ < width) out_mem(o, " ", 1);
}

static void out_uuid(out_t *o, const uint8_t *u) {
	static const char hex[] = "0123456789ABCDEF";
	char b[37];
	size_t n = 0;
	for (int i = 0; i < 16; i++) {
		if (i == 4 || i == 6 || i == 8 || i == 10) b[n++] = '-';
		b[n++] = hex[u[i] >> 4]; b[n++] = hex[u[i] & 15];
	}
	out_mem(o, b, n);
}

// ---- Time, identity and the report file ----

static time_t now_seconds(void) {
	if (g_test_time) return g_test_time;
	struct timespec ts;
	clock_gettime(CLOCK_REALTIME, &ts);
	return ts.tv_sec;
}
static long utc_offset(void) { return g_test_time ? g_test_offset : atomic_load(&g_utc_offset); }
static pid_t report_pid(void) { return g_test_pid ? g_test_pid : getpid(); }

static void update_utc_offset(void) {
	time_t now = time(NULL);
	struct tm tm;
	if (localtime_r(&now, &tm)) atomic_store(&g_utc_offset, tm.tm_gmtoff);
}

static void set_report_path(const char *dir, const char *name) {
	size_t d = strlen(dir), n = strlen(name);
	if (d + 1 + n + 1 > sizeof g_report_path) return;
	memcpy(g_report_path, dir, d);
	g_report_path[d] = '/';
	memcpy(g_report_path + d + 1, name, n + 1);
	atomic_store(&g_report_path_set, 1);
}

// A new file. It never opens a file that exists, and never follows a link.
static int open_report(void) {
	const char *dirs[2] = {g_report_dir, g_fallback_dir};
	time_t when = now_seconds();
	long offset = utc_offset();
	pid_t pid = report_pid();
	for (int d = 0; d < 2; d++) {
		if (!dirs[d][0]) continue;
		int dfd = open(dirs[d], O_RDONLY | O_DIRECTORY | O_CLOEXEC);
		if (dfd < 0) continue;
		for (int suffix = 0; suffix <= H2_CRASH_MAX_SUFFIX; suffix++) {
			char name[96];
			if (!h2_crash_format_name(name, sizeof name, when, offset, pid, suffix)) break;
			int fd = openat(dfd, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
			if (fd >= 0) {
				close(dfd);
				set_report_path(dirs[d], name);
				return fd;
			}
			if (errno != EEXIST) break;
		}
		close(dfd);
	}
	return -1;
}

// ---- The report ----

typedef struct {
	const char *kind; // NULL for a signal
	int sig;
	const siginfo_t *info;
	const ucontext_t *uc;
	const char *message;
	const char *details;
	uintptr_t pc, fp;
} event_t;

static const char *signal_name(int sig) {
	switch (sig) {
	case SIGSEGV: return "SIGSEGV";
	case SIGBUS: return "SIGBUS";
	case SIGILL: return "SIGILL";
	case SIGFPE: return "SIGFPE";
	case SIGTRAP: return "SIGTRAP";
	case SIGABRT: return "SIGABRT";
	default: return "signal";
	}
}

// arm64 user addresses use 47 bits. Removes pointer authentication bits, if there are any.
static uintptr_t strip_pointer(uintptr_t p) { return p & 0x00007fffffffffffULL; }

static int safe_read(uintptr_t addr, void *dst, size_t size) {
	vm_size_t got = 0;
	kern_return_t kr = vm_read_overwrite(mach_task_self(), (vm_address_t)addr, size, (vm_address_t)dst, &got);
	return kr == KERN_SUCCESS && got == size;
}

static int collect_frames(uintptr_t pc, uintptr_t fp, uintptr_t *frames, int max) {
	int n = 0;
	if (pc) frames[n++] = strip_pointer(pc);
	while (n < max && fp && (fp & 7) == 0) {
		uintptr_t pair[2];
		if (!safe_read(fp, pair, sizeof pair)) break;
		uintptr_t ret = strip_pointer(pair[1]);
		if (!ret) break;
		frames[n++] = ret;
		// The stack grows down, so each caller's frame is at a higher address.
		if (pair[0] <= fp) break;
		fp = pair[0];
	}
	return n;
}

static void out_frame_place(out_t *o, uintptr_t addr) {
	const image_t *img = image_for(addr);
	if (img) {
		out_str(o, base_name(img->path));
		out_str(o, " + ");
		out_hex(o, addr - img->header, 0);
	} else {
		out_str(o, "(not in a loaded image)");
	}
}

static void out_file_tail(out_t *o, const char *path, size_t tail) {
	if (!path[0]) { out_str(o, "(no file is set)\n"); return; }
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0) { out_str(o, "(cannot open the file, error "); out_dec(o, errno); out_str(o, ")\n"); return; }
	off_t end = lseek(fd, 0, SEEK_END);
	off_t start = end > (off_t)tail ? end - (off_t)tail : 0;
	if (end < 0 || lseek(fd, start, SEEK_SET) < 0) { close(fd); out_str(o, "(cannot read the file)\n"); return; }
	char buf[2048];
	int skip_partial = start > 0;
	ssize_t r;
	while ((r = read(fd, buf, sizeof buf)) > 0) {
		const char *p = buf;
		size_t n = (size_t)r;
		if (skip_partial) {
			const char *nl = memchr(p, '\n', n);
			if (!nl) continue;
			n -= (size_t)(nl + 1 - p);
			p = nl + 1;
			skip_partial = 0;
		}
		out_mem(o, p, n);
	}
	close(fd);
	out_str(o, "\n");
}

static void write_report(int fd, const event_t *ev) {
	out_t o = {.fd = fd, .limit = g_limit};

	out_str(&o, "Hell2Pomegranate crash report\n");
	out_str(&o, "Send this file to the person who helps you with Hell2Pomegranate. "
		"It can contain your Mac user name and text from mods.\n\n");
	out_str(&o, g_header);
	const image_t *main_img = image_for(g_main_header);
	if (!main_img) {
		int n = atomic_load(&g_image_count);
		for (int i = 0; i < n; i++) if (g_images[i].header == g_main_header) main_img = &g_images[i];
	}
	out_str(&o, "Game UUID: ");
	if (main_img && main_img->has_uuid) out_uuid(&o, main_img->uuid); else out_str(&o, "unknown");
	out_str(&o, "\n");

	civil_t c = to_civil(now_seconds(), utc_offset());
	char t[32];
	size_t n = put_digits(t, (unsigned)(c.year < 0 ? 0 : c.year), 4);
	t[n++] = '-'; n += put_digits(t + n, c.mon, 2); t[n++] = '-'; n += put_digits(t + n, c.day, 2);
	t[n++] = ' '; n += put_digits(t + n, c.hour, 2); t[n++] = ':'; n += put_digits(t + n, c.min, 2);
	t[n++] = ':'; n += put_digits(t + n, c.sec, 2);
	out_str(&o, "Time: "); out_mem(&o, t, n);
	long off = utc_offset();
	out_str(&o, off < 0 ? " UTC-" : " UTC+");
	long aoff = off < 0 ? -off : off;
	n = put_digits(t, (unsigned)(aoff / 3600), 2); t[n++] = ':'; n += put_digits(t + n, (unsigned)(aoff / 60 % 60), 2);
	out_mem(&o, t, n);
	out_str(&o, "\nProcess: "); out_dec(&o, report_pid()); out_str(&o, "\n");

	out_str(&o, "\n== Event ==\n");
	if (!ev->kind) {
		out_str(&o, "Type: signal\nSignal: "); out_str(&o, signal_name(ev->sig));
		out_str(&o, " ("); out_dec(&o, ev->sig); out_str(&o, ")\n");
		if (ev->info) {
			out_str(&o, "Code: "); out_dec(&o, ev->info->si_code); out_str(&o, "\n");
			out_str(&o, "Fault address: "); out_hex(&o, (uintptr_t)ev->info->si_addr, 16); out_str(&o, "\n");
		}
	} else {
		out_str(&o, "Type: "); out_str(&o, ev->kind); out_str(&o, "\n");
		out_str(&o, "Message: "); out_str(&o, ev->message ? ev->message : "(none)"); out_str(&o, "\n");
	}
	uint64_t tid = 0;
	pthread_threadid_np(NULL, &tid);
	out_str(&o, "Thread: "); out_dec(&o, (long long)tid);
	out_str(&o, pthread_main_np() ? " (main thread)\n" : "\n");
	out_flush(&o);

	if (ev->uc) {
		out_str(&o, "\n== Registers ==\n");
#if defined(__arm64__)
		const _STRUCT_MCONTEXT64 *mc = ev->uc->uc_mcontext;
		if (mc) {
			for (int i = 0; i < 29; i++) {
				char name[8] = "x";
				size_t ln = 1 + h2_crash_format_dec(name + 1, i);
				out_mem(&o, name, ln); out_pad(&o, ln, 5);
				out_hex(&o, mc->__ss.__x[i], 16);
				out_str(&o, (i % 3 == 2) ? "\n" : "   ");
			}
			out_str(&o, "\nfp   "); out_hex(&o, __darwin_arm_thread_state64_get_fp(mc->__ss), 16);
			out_str(&o, "   lr   "); out_hex(&o, __darwin_arm_thread_state64_get_lr(mc->__ss), 16);
			out_str(&o, "   sp   "); out_hex(&o, __darwin_arm_thread_state64_get_sp(mc->__ss), 16);
			out_str(&o, "\npc   "); out_hex(&o, __darwin_arm_thread_state64_get_pc(mc->__ss), 16);
			out_str(&o, "   cpsr "); out_hex(&o, mc->__ss.__cpsr, 8);
			out_str(&o, "   far  "); out_hex(&o, mc->__es.__far, 16);
			out_str(&o, "   esr  "); out_hex(&o, mc->__es.__esr, 8);
			out_str(&o, "\n");
		}
#else
		out_str(&o, "(not recorded on this CPU)\n");
#endif
	}

	uintptr_t frames[H2_CRASH_MAX_FRAMES];
	int nframes = collect_frames(ev->pc, ev->fp, frames, H2_CRASH_MAX_FRAMES);
	out_str(&o, "\n== Stack trace ==\n");
	for (int i = 0; i < nframes; i++) {
		char num[24];
		size_t ln = h2_crash_format_dec(num, i);
		out_mem(&o, num, ln); out_pad(&o, ln, 4);
		out_hex(&o, frames[i], 16); out_str(&o, "  ");
		out_frame_place(&o, frames[i]);
		out_str(&o, "\n");
	}
	if (!nframes) out_str(&o, "(no frames)\n");
	out_flush(&o);
	fsync(fd);

	if (ev->details) {
		out_str(&o, "\n== Lua traceback ==\n");
		out_str(&o, ev->details);
		out_str(&o, "\n");
	}

	out_str(&o, "\n== Last Lua mod and file ==\n");
	const char *note = g_lua_note[atomic_load(&g_lua_note_index)];
	out_str(&o, note[0] ? note : "(none)");
	out_str(&o, "\nThis is the last place that Hell2Pomegranate noted. The crash can be in other code.\n");

	out_str(&o, "\n== Mods ==\n");
	if (atomic_load(&g_mod_list_set)) out_str(&o, g_mod_list[atomic_load(&g_mod_list_index)]);
	else out_str(&o, "(no list: the mods were not loaded yet)\n");

	out_str(&o, "\n== Images ==\n");
	int nimg = atomic_load(&g_image_count);
	for (int i = 0; i < nimg; i++) {
		const image_t *img = &g_images[i];
		if (atomic_load(&img->removed)) continue;
		out_hex(&o, img->header, 16); out_str(&o, "  ");
		if (img->has_uuid) out_uuid(&o, img->uuid); else out_str(&o, "(no UUID)                           ");
		out_str(&o, "  "); out_str(&o, img->path[0] ? img->path : "(unknown path)");
		out_str(&o, "\n");
	}
	if (atomic_load(&g_images_dropped)) {
		out_dec(&o, atomic_load(&g_images_dropped)); out_str(&o, " more images are not in the table.\n");
	}
	out_flush(&o);
	fsync(fd);

	out_str(&o, "\n== LogOutput.log (last 64 KB) ==\n");
	if (!ev->kind) out_str(&o, "(Lines that the logger did not write yet are not here.)\n");
	out_file_tail(&o, g_mod_log, H2_CRASH_MOD_LOG_TAIL);
	out_str(&o, "\n== Startup log (last 16 KB) ==\n");
	out_file_tail(&o, g_startup_log, H2_CRASH_STARTUP_LOG_TAIL);
	out_flush(&o);
	fsync(fd);

	// Last, because it reads the most memory. Symbol names that start with _Z are C++ names (use c++filt).
	out_str(&o, "\n== Symbol names ==\n");
	for (int i = 0; i < nframes; i++) {
		// A return address can be the first instruction after the function, so look up the call instruction.
		uintptr_t look = i > 0 ? frames[i] - 1 : frames[i];
		const image_t *img = image_for(look);
		uintptr_t start = 0;
		const char *sym = symbol_for(img, look, &start);
		char num[24];
		size_t ln = h2_crash_format_dec(num, i);
		out_mem(&o, num, ln); out_pad(&o, ln, 4);
		if (img) { out_str(&o, base_name(img->path)); out_str(&o, "  "); }
		if (sym) {
			if (sym[0] == '_') sym++;
			out_str(&o, sym); out_str(&o, " + "); out_dec(&o, (long long)(frames[i] - start));
		} else {
			out_str(&o, "(no name)");
		}
		out_str(&o, "\n");
	}
	out_str(&o, "\n== End ==\n");
	out_flush(&o);
	fsync(fd);
}

// One line, for logs and for a later event. Signal-safe.
static void append_line(const char *path, const char *a, const char *b, const char *c) {
	if (!path || !path[0]) return;
	int fd = open(path, O_WRONLY | O_APPEND | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0) return;
	out_t o = {.fd = fd, .limit = 4096};
	out_str(&o, a); out_str(&o, b); out_str(&o, c); out_str(&o, "\n");
	out_flush(&o);
	close(fd);
}

static void log_report_path(void) {
	if (!atomic_load(&g_report_path_set)) return;
	out_t o = {.fd = STDERR_FILENO, .limit = 4096};
	out_str(&o, "Hell2Pomegranate: crash report: "); out_str(&o, g_report_path); out_str(&o, "\n");
	out_flush(&o);
	append_line(g_mod_log, "[Hell2Pomegranate] crash report: ", g_report_path, "");
}

// Waits for a report that another thread is writing. Signal-safe.
static void wait_for_report(void) {
	struct timespec ten_ms = {0, 10 * 1000 * 1000};
	for (int i = 0; i < 500 && atomic_load(&g_state) == 1; i++) nanosleep(&ten_ms, NULL);
}

static uint64_t this_thread(void) {
	uint64_t tid = 0;
	pthread_threadid_np(NULL, &tid);
	return tid;
}

// ---- The signal handler ----

static int is_hardware_fault(int sig, const siginfo_t *info) {
	// A fault comes back when the handler returns. A signal from kill, raise or abort has a code of SI_USER or more.
	return sig != SIGABRT && info && info->si_code > 0 && info->si_code < SI_USER;
}

static void pass_on(int sig, const siginfo_t *info) {
	g_passing_on[sig] = 1;
	struct sigaction prev = g_previous[sig];
	if (!(prev.sa_flags & SA_SIGINFO) && prev.sa_handler == SIG_IGN) prev.sa_handler = SIG_DFL;
	if (sigaction(sig, &prev, NULL) != 0) {
		struct sigaction dfl;
		memset(&dfl, 0, sizeof dfl);
		dfl.sa_handler = SIG_DFL;
		sigaction(sig, &dfl, NULL);
	}
	// A fault happens again when this returns, and goes to the previous handler with its original details.
	// Other signals must be sent again.
	if (!is_hardware_fault(sig, info)) raise(sig);
}

static void on_crash_signal(int sig, siginfo_t *info, void *context) {
	int saved_errno = errno;
	if (sig <= 0 || sig >= NSIG) return;
	if (g_passing_on[sig]) {
		// The previous handler sent it back to us. Stop here with the default action.
		struct sigaction dfl;
		memset(&dfl, 0, sizeof dfl);
		dfl.sa_handler = SIG_DFL;
		sigaction(sig, &dfl, NULL);
		if (!is_hardware_fault(sig, info)) raise(sig);
		errno = saved_errno;
		return;
	}

	int expected = 0;
	if (atomic_compare_exchange_strong(&g_state, &expected, 1)) {
		atomic_store(&g_writer_thread, this_thread());
		event_t ev = {.sig = sig, .info = info, .uc = (const ucontext_t *)context};
#if defined(__arm64__)
		if (ev.uc && ev.uc->uc_mcontext) {
			ev.pc = __darwin_arm_thread_state64_get_pc(ev.uc->uc_mcontext->__ss);
			ev.fp = __darwin_arm_thread_state64_get_fp(ev.uc->uc_mcontext->__ss);
		}
#endif
		int fd = open_report();
		if (fd >= 0) {
			write_report(fd, &ev);
			close(fd);
			log_report_path();
		} else {
			out_t o = {.fd = STDERR_FILENO, .limit = 4096};
			out_str(&o, "Hell2Pomegranate: cannot write a crash report, error "); out_dec(&o, errno); out_str(&o, "\n");
			out_flush(&o);
		}
		atomic_store(&g_state, 2);
	} else {
		if (atomic_load(&g_writer_thread) != this_thread()) wait_for_report();
		if (atomic_load(&g_state) == 2 && atomic_load(&g_report_path_set)) {
			append_line(g_report_path, "Later event: signal ", signal_name(sig), "");
		}
	}
	pass_on(sig, info);
	errno = saved_errno;
}

// ---- Setup ----

void h2_crash_set_folders(const char *report_dir, const char *fallback_dir) {
	if (report_dir) copy_text(g_report_dir, sizeof g_report_dir, report_dir);
	if (fallback_dir) copy_text(g_fallback_dir, sizeof g_fallback_dir, fallback_dir);
	update_utc_offset();
}

void h2_crash_set_logs(const char *mod_log, const char *startup_log) {
	if (mod_log) copy_text(g_mod_log, sizeof g_mod_log, mod_log);
	if (startup_log) copy_text(g_startup_log, sizeof g_startup_log, startup_log);
}

void h2_crash_set_header(const char *text) { copy_text(g_header, sizeof g_header, text); }

void h2_crash_set_mod_list(const char *text) {
	int next = 1 - atomic_load(&g_mod_list_index);
	copy_text(g_mod_list[next], sizeof g_mod_list[next], text);
	atomic_store(&g_mod_list_index, next);
	atomic_store(&g_mod_list_set, 1);
}

void h2_crash_note_lua(const char *mod, const char *where) {
	int next = 1 - atomic_load(&g_lua_note_index);
	char *buf = g_lua_note[next];
	size_t cap = sizeof g_lua_note[next], n = 0;
	const char *parts[3] = {mod ? mod : "(game)", ": ", where ? where : ""};
	for (int i = 0; i < 3; i++) {
		size_t len = strlen(parts[i]);
		if (len > cap - 1 - n) len = cap - 1 - n;
		memcpy(buf + n, parts[i], len);
		n += len;
	}
	buf[n] = 0;
	atomic_store(&g_lua_note_index, next);
}

static void sysctl_text(const char *name, char *out, size_t cap) {
	size_t len = cap;
	if (sysctlbyname(name, out, &len, NULL, 0) != 0 || len == 0) copy_text(out, cap, "unknown");
	else out[len < cap ? len : cap - 1] = 0;
}

size_t h2_crash_system_info(char *out, size_t cap) {
	char version[64], build[64], cpu[128], model[64];
	sysctl_text("kern.osproductversion", version, sizeof version);
	sysctl_text("kern.osversion", build, sizeof build);
	sysctl_text("machdep.cpu.brand_string", cpu, sizeof cpu);
	sysctl_text("hw.model", model, sizeof model);
	int n = snprintf(out, cap, "macOS: %s (%s)\nCPU: %s\nModel: %s\n", version, build, cpu, model);
	return n < 0 ? 0 : ((size_t)n < cap ? (size_t)n : cap - 1);
}

static int install_one(int sig) {
	struct sigaction sa, old;
	memset(&sa, 0, sizeof sa);
	sa.sa_sigaction = on_crash_signal;
	sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset(&sa.sa_mask);
	for (size_t i = 0; i < H2_CRASH_SIGNAL_COUNT; i++) sigaddset(&sa.sa_mask, k_signals[i]);
	if (sigaction(sig, &sa, &old) != 0) return 0;
	if (!((old.sa_flags & SA_SIGINFO) && old.sa_sigaction == on_crash_signal)) g_previous[sig] = old;
	return 1;
}

int h2_crash_install(void) {
	static int images_registered;
	update_utc_offset();
	if (!images_registered) {
		images_registered = 1;
		g_main_header = (uintptr_t)_dyld_get_image_header(0);
		_dyld_register_func_for_add_image(on_add_image);
		_dyld_register_func_for_remove_image(on_remove_image);
	}
	// A stack overflow leaves no stack for the handler. This alternate stack is for the calling thread only.
	static int alt_stack;
	if (!alt_stack) {
		size_t size = 128 * 1024;
		void *mem = malloc(size);
		if (mem) {
			stack_t ss = {.ss_sp = mem, .ss_size = size, .ss_flags = 0};
			if (sigaltstack(&ss, NULL) == 0) alt_stack = 1;
			else free(mem);
		}
	}
	int n = 0;
	for (size_t i = 0; i < H2_CRASH_SIGNAL_COUNT; i++) n += install_one(k_signals[i]);
	return n;
}

int h2_crash_check_handlers(void) {
	update_utc_offset();
	int n = 0;
	for (size_t i = 0; i < H2_CRASH_SIGNAL_COUNT; i++) {
		struct sigaction cur;
		if (sigaction(k_signals[i], NULL, &cur) != 0) continue;
		if ((cur.sa_flags & SA_SIGINFO) && cur.sa_sigaction == on_crash_signal) continue;
		n += install_one(k_signals[i]);
	}
	return n;
}

// ---- Events that are not signals ----

static size_t first_line_length(const char *s, size_t max) {
	size_t n = 0;
	while (s && s[n] && s[n] != '\n' && n < max) n++;
	return n;
}

__attribute__((noinline)) int h2_crash_report_event(const char *kind, const char *message, const char *details) {
	int expected = 0;
	if (atomic_compare_exchange_strong(&g_state, &expected, 1)) {
		atomic_store(&g_writer_thread, this_thread());
		event_t ev = {.kind = kind ? kind : "event", .message = message, .details = details,
			.fp = (uintptr_t)__builtin_frame_address(0)};
		int fd = open_report();
		int ok = fd >= 0;
		if (ok) {
			write_report(fd, &ev);
			close(fd);
			log_report_path();
		}
		atomic_store(&g_state, 2);
		return ok;
	}
	if (atomic_load(&g_writer_thread) != this_thread()) wait_for_report();
	if (atomic_load(&g_state) != 2 || !atomic_load(&g_report_path_set)) return 0;
	char line[300];
	size_t n = first_line_length(message, 200);
	snprintf(line, sizeof line, "%s: %.*s", kind ? kind : "event", (int)n, message ? message : "");
	append_line(g_report_path, "Later event: ", line, "");
	return 1;
}

const char *h2_crash_report_path(void) {
	return atomic_load(&g_report_path_set) ? g_report_path : NULL;
}
