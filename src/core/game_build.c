#include "game_build.h"

#include <CoreFoundation/CoreFoundation.h>
#include <stdlib.h>
#include <string.h>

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
