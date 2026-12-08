// The game's reports to Supergiant (ADR 0008): crash reports and metrics (Backtrace.framework, started by the game's
// +[Backtrace init]) and the bug reporter (-[AppDelegate launchBugReporter]). With mods on, they are stopped.
#pragma once

#include <objc/runtime.h>

#ifdef __cplusplus
extern "C" {
#endif

// Sets the implementation of the method `selector` of the class `class_name` to `imp`. If `class_method` is not 0,
// it is a class method ("+"). Returns 1 if it is replaced. Returns 0 if the class does not exist, or if the class
// does not have its own method with that name. A method that the class only gets from a superclass is not changed.
int h2_replace_own_method(const char *class_name, int class_method, const char *selector, IMP imp);

#ifdef __cplusplus
}
#endif
