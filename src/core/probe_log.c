#include "probe_log.h"

#include "console.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 1024
#endif

int h2_probe_log_recognized(const char *name) {
	if (!name) return 0;
	if (strcmp(name, "probe.log") == 0) return 1;
	// probe-YYYYMMDD-HHMMSS-<pid>.log
	unsigned y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0, pid = 0;
	int n = 0;
	if (sscanf(name, "probe-%4u%2u%2u-%2u%2u%2u-%u.log%n", &y, &mo, &d, &h, &mi, &s, &pid, &n) == 7
		&& n > 0 && name[n] == '\0' && y >= 1970 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31
		&& h <= 23 && mi <= 59 && s <= 60) {
		return 1;
	}
	return 0;
}

char *h2_probe_log_name(time_t when, pid_t pid) {
	struct tm tm;
	if (!localtime_r(&when, &tm) || pid < 1) return NULL;
	return h2_format("probe-%04d%02d%02d-%02d%02d%02d-%d.log",
		tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, (int)pid);
}

static int same_path(const char *a, const char *b) {
	if (!a || !b) return 0;
	char ra[PATH_MAX], rb[PATH_MAX];
	if (!realpath(a, ra) || !realpath(b, rb)) return strcmp(a, b) == 0;
	return strcmp(ra, rb) == 0;
}

typedef struct {
	char *path;
	char *name;
	time_t mtime;
	off_t size;
} probe_entry;

static int cmp_newest_first(const void *a, const void *b) {
	const probe_entry *x = a, *y = b;
	if (x->mtime != y->mtime) return x->mtime > y->mtime ? -1 : 1;
	return strcmp(x->name, y->name);
}

static void free_entries(probe_entry *list, size_t count) {
	for (size_t i = 0; i < count; i++) {
		free(list[i].path);
		free(list[i].name);
	}
	free(list);
}

static probe_entry *list_probe_logs(const char *log_dir, size_t *count_out) {
	*count_out = 0;
	DIR *dir = opendir(log_dir);
	if (!dir) return NULL;
	probe_entry *list = NULL;
	size_t count = 0, cap = 0;
	struct dirent *ent;
	while ((ent = readdir(dir))) {
		if (!h2_probe_log_recognized(ent->d_name)) continue;
		char *path = h2_format("%s/%s", log_dir, ent->d_name);
		if (!path) continue;
		struct stat st;
		if (lstat(path, &st) != 0 || (!S_ISREG(st.st_mode) && !S_ISLNK(st.st_mode))) {
			free(path);
			continue;
		}
		// The probe.log symlink is only a pointer. Count the real dated files and a legacy regular probe.log.
		if (S_ISLNK(st.st_mode) && strcmp(ent->d_name, "probe.log") == 0) {
			free(path);
			continue;
		}
		if (count == cap) {
			cap = cap ? cap * 2 : 8;
			probe_entry *grown = realloc(list, cap * sizeof *list);
			if (!grown) {
				free(path);
				free_entries(list, count);
				closedir(dir);
				return NULL;
			}
			list = grown;
		}
		list[count].path = path;
		list[count].name = strdup(ent->d_name);
		list[count].mtime = st.st_mtime;
		list[count].size = S_ISREG(st.st_mode) ? st.st_size : 0;
		if (!list[count].name) {
			free(path);
			free_entries(list, count);
			closedir(dir);
			return NULL;
		}
		count++;
	}
	closedir(dir);
	*count_out = count;
	return list;
}

int h2_probe_log_cleanup(const char *log_dir, const char *current_path, int keep_count, size_t max_total) {
	if (!log_dir || keep_count < 1) return -1;
	size_t count = 0;
	probe_entry *list = list_probe_logs(log_dir, &count);
	if (!list && count == 0) return 0;
	if (!list) return -1;
	qsort(list, count, sizeof *list, cmp_newest_first);

	size_t total = 0;
	int kept = 0;
	for (size_t i = 0; i < count; i++) {
		int is_current = current_path && same_path(list[i].path, current_path);
		int keep = is_current;
		if (!keep && kept < keep_count) {
			size_t next = total + (list[i].size > 0 ? (size_t)list[i].size : 0);
			if (next <= max_total || kept == 0) keep = 1;
		}
		if (keep) {
			total += list[i].size > 0 ? (size_t)list[i].size : 0;
			kept++;
			continue;
		}
		struct stat st;
		if (lstat(list[i].path, &st) == 0 && S_ISREG(st.st_mode) && h2_probe_log_recognized(list[i].name)) {
			unlink(list[i].path);
		}
	}
	free_entries(list, count);
	return 0;
}

static int migrate_legacy_probe_log(const char *log_dir) {
	char *legacy = h2_format("%s/probe.log", log_dir);
	if (!legacy) return -1;
	struct stat st;
	if (lstat(legacy, &st) != 0) {
		free(legacy);
		return 0;
	}
	if (S_ISLNK(st.st_mode)) {
		free(legacy);
		return 0;
	}
	if (!S_ISREG(st.st_mode)) {
		free(legacy);
		return -1;
	}
	char *renamed = h2_probe_log_name(st.st_mtime > 0 ? st.st_mtime : time(NULL), 1);
	if (!renamed) {
		free(legacy);
		return -1;
	}
	char *dest = h2_format("%s/%s", log_dir, renamed);
	free(renamed);
	if (!dest) {
		free(legacy);
		return -1;
	}
	// If the destination exists, pick another pid-like suffix.
	for (int n = 1; n < 1000 && (lstat(dest, &st) == 0 || errno != ENOENT); n++) {
		free(dest);
		char *again = h2_probe_log_name(time(NULL), n + 1);
		dest = again ? h2_format("%s/%s", log_dir, again) : NULL;
		free(again);
		if (!dest) {
			free(legacy);
			return -1;
		}
	}
	int rc = rename(legacy, dest);
	free(legacy);
	free(dest);
	return rc == 0 ? 0 : -1;
}

static int point_probe_log_link(const char *log_dir, const char *current_name) {
	char *link_path = h2_format("%s/probe.log", log_dir);
	if (!link_path) return -1;
	struct stat st;
	if (lstat(link_path, &st) == 0) {
		if (S_ISLNK(st.st_mode) || S_ISREG(st.st_mode)) unlink(link_path);
		else {
			free(link_path);
			return -1;
		}
	}
	int rc = symlink(current_name, link_path);
	free(link_path);
	return rc == 0 ? 0 : -1;
}

char *h2_probe_log_begin(const char *log_dir, pid_t pid, time_t when) {
	if (!log_dir || pid < 1) return NULL;
	if (mkdir(log_dir, 0755) != 0 && errno != EEXIST) return NULL;
	(void)migrate_legacy_probe_log(log_dir);

	char *name = h2_probe_log_name(when, pid);
	if (!name) return NULL;
	char *path = h2_format("%s/%s", log_dir, name);
	if (!path) {
		free(name);
		return NULL;
	}
	// O_EXCL: do not replace an existing file. O_NOFOLLOW: do not write through a link.
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
	if (fd < 0) {
		free(name);
		free(path);
		return NULL;
	}
	close(fd);
	(void)point_probe_log_link(log_dir, name);
	(void)h2_probe_log_cleanup(log_dir, path, H2_PROBE_KEEP, H2_PROBE_MAX_TOTAL);
	free(name);
	return path;
}

int h2_probe_log_trim(const char *log_path, size_t max_bytes, size_t head_bytes, size_t tail_bytes) {
	if (!log_path || max_bytes < head_bytes + tail_bytes + 64) return -1;
	struct stat st;
	if (lstat(log_path, &st) != 0 || !S_ISREG(st.st_mode)) return -1;
	if ((size_t)st.st_size <= max_bytes) return 0;

	int in = open(log_path, O_RDONLY | O_NOFOLLOW);
	if (in < 0) return -1;
	char *head = malloc(head_bytes);
	char *tail = malloc(tail_bytes);
	if (!head || !tail) {
		free(head);
		free(tail);
		close(in);
		return -1;
	}
	ssize_t head_got = read(in, head, head_bytes);
	if (head_got < 0) {
		free(head);
		free(tail);
		close(in);
		return -1;
	}
	off_t size = st.st_size;
	off_t tail_off = size > (off_t)tail_bytes ? size - (off_t)tail_bytes : 0;
	if (lseek(in, tail_off, SEEK_SET) < 0) {
		free(head);
		free(tail);
		close(in);
		return -1;
	}
	ssize_t tail_got = read(in, tail, tail_bytes);
	close(in);
	if (tail_got < 0) {
		free(head);
		free(tail);
		return -1;
	}

	char *tmp = h2_format("%s.trim.%d", log_path, (int)getpid());
	if (!tmp) {
		free(head);
		free(tail);
		return -1;
	}
	int out = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
	if (out < 0) {
		free(tmp);
		free(head);
		free(tail);
		return -1;
	}
	const char *mark = "\n... Hell2Pomegranate left out log lines here to keep the size limit ...\n";
	int ok = write(out, head, (size_t)head_got) == head_got
		&& write(out, mark, strlen(mark)) == (ssize_t)strlen(mark)
		&& write(out, tail, (size_t)tail_got) == tail_got;
	if (ok) ok = fsync(out) == 0;
	close(out);
	free(head);
	free(tail);
	if (!ok) {
		unlink(tmp);
		free(tmp);
		return -1;
	}
	// Replace only if the path is still a regular file we opened as the log.
	if (lstat(log_path, &st) != 0 || !S_ISREG(st.st_mode) || rename(tmp, log_path) != 0) {
		unlink(tmp);
		free(tmp);
		return -1;
	}
	free(tmp);
	return 0;
}
