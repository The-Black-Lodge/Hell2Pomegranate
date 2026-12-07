// The user's home folder. Do not use /tmp when HOME is unset.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// env_home wins when it is set. Otherwise passwd_dir is used. NULL if both are empty.
// The result points at one of the arguments. It is not a new string.
const char *h2_home_from(const char *env_home, const char *passwd_dir);

// getenv("HOME"), then the user record. The result is not for free(). NULL if neither is set.
const char *h2_home_dir(void);

#ifdef __cplusplus
}
#endif
