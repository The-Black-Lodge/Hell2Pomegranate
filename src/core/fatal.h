// A deliberate stop the player can read.
#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Logs the message, shows an alert, then stops the process. Does not return.
void h2_fatal_stop(const char *message) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif
