#include "home.h"

#include <pwd.h>
#include <stdlib.h>
#include <unistd.h>

const char *h2_home_from(const char *env_home, const char *passwd_dir) {
	if (env_home && env_home[0]) return env_home;
	if (passwd_dir && passwd_dir[0]) return passwd_dir;
	return NULL;
}

const char *h2_home_dir(void) {
	struct passwd *pw = getpwuid(getuid());
	return h2_home_from(getenv("HOME"), pw ? pw->pw_dir : NULL);
}
