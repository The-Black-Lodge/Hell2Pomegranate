// A font file the overlay may read. A link is refused.
#pragma once

#include <sys/stat.h>
#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline int h2_overlay_font_is_file(const char *path) {
	struct stat st;
	if (!path || lstat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) return 0;
	return 1;
}

#ifdef __cplusplus
}
#endif
