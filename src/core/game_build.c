#include "game_build.h"

#include <CoreFoundation/CoreFoundation.h>
#include <fcntl.h>
#include <strings.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *const k_tested_builds[] = {
	"1.143476",
	NULL,
};

int h2_game_build_is_tested(const char *short_version) {
	if (!short_version || !short_version[0]) return 0;
	for (int i = 0; k_tested_builds[i]; i++) {
		if (strcmp(short_version, k_tested_builds[i]) == 0) return 1;
	}
	return 0;
}

static int starts_section(const char *line, size_t len, const char *name) {
	size_t n = strlen(name);
	if (len < n + 2 || line[0] != '[') return 0;
	if (strncmp(line + 1, name, n) != 0 || line[1 + n] != ']') return 0;
	for (size_t i = n + 2; i < len; i++) {
		if (line[i] != ' ' && line[i] != '\t' && line[i] != '\r') return 0;
	}
	return 1;
}

static const char *skip_space(const char *p, const char *end) {
	while (p < end && (*p == ' ' || *p == '\t')) p++;
	return p;
}

int h2_config_text_allows_untested_build(const char *text) {
	if (!text) return 0;
	int in_game = 0;
	const char *p = text;
	while (*p) {
		const char *end = strchr(p, '\n');
		if (!end) end = p + strlen(p);
		size_t len = (size_t)(end - p);
		const char *line = p;
		while (len && (*line == ' ' || *line == '\t')) {
			line++;
			len--;
		}
		if (len && line[0] == '[') {
			in_game = starts_section(line, len, "Game");
		} else if (in_game && len >= 20 && strncmp(line, "Allow Untested Build", 20) == 0) {
			const char *eq = line + 20;
			const char *stop = line + len;
			eq = skip_space(eq, stop);
			if (eq < stop && *eq == '=') {
				const char *value = skip_space(eq + 1, stop);
				size_t left = (size_t)(stop - value);
				while (left && (value[left - 1] == ' ' || value[left - 1] == '\t' || value[left - 1] == '\r')) left--;
				if (left == 4 && strncasecmp(value, "true", 4) == 0) return 1;
			}
		}
		if (*end == '\0') break;
		p = end + 1;
	}
	return 0;
}

int h2_config_file_allows_untested_build(const char *path) {
	if (!path) return 0;
	struct stat st;
	if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 || st.st_size > 65536) return 0;
	int fd = open(path, O_RDONLY | O_NOFOLLOW);
	if (fd < 0) return 0;
	char *text = malloc((size_t)st.st_size + 1);
	if (!text) {
		close(fd);
		return 0;
	}
	size_t got = 0;
	while (got < (size_t)st.st_size) {
		ssize_t n = read(fd, text + got, (size_t)st.st_size - got);
		if (n < 0) {
			free(text);
			close(fd);
			return 0;
		}
		if (n == 0) break;
		got += (size_t)n;
	}
	close(fd);
	text[got] = '\0';
	int allow = h2_config_text_allows_untested_build(text);
	free(text);
	return allow;
}

int h2_untested_build_blocks_mods(const char *short_version, const char *config_path) {
	if (h2_game_build_is_tested(short_version)) return 0;
	if (h2_config_file_allows_untested_build(config_path)) return 0;
	return 1;
}

char *h2_copy_game_short_version(void) {
	CFBundleRef bundle = CFBundleGetMainBundle();
	if (!bundle) return NULL;
	CFStringRef value = CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("CFBundleShortVersionString"));
	if (!value) return NULL;
	CFIndex bytes = CFStringGetMaximumSizeForEncoding(CFStringGetLength(value), kCFStringEncodingUTF8) + 1;
	if (bytes < 2) return NULL;
	char *buf = malloc((size_t)bytes);
	if (!buf) return NULL;
	if (!CFStringGetCString(value, buf, bytes, kCFStringEncodingUTF8) || !buf[0]) {
		free(buf);
		return NULL;
	}
	return buf;
}
