#include "game_reports.h"

#include <stdlib.h>

int h2_replace_own_method(const char *class_name, int class_method, const char *selector, IMP imp) {
	if (!class_name || !selector || !imp) return 0;
	Class cls = objc_getClass(class_name);
	if (!cls) return 0;
	if (class_method) cls = object_getClass((id)cls); // the metaclass has the class methods
	SEL sel = sel_registerName(selector);
	unsigned int count = 0;
	Method *methods = class_copyMethodList(cls, &count);
	Method found = NULL;
	for (unsigned int i = 0; i < count; i++) {
		if (method_getName(methods[i]) == sel) {
			found = methods[i];
			break;
		}
	}
	free(methods);
	if (!found) return 0;
	method_setImplementation(found, imp);
	return 1;
}
