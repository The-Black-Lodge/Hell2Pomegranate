#include "fatal.h"

#include "overlay.h"

#include <CoreFoundation/CoreFoundation.h>
#include <stdlib.h>

void h2_fatal_stop(const char *message) {
	if (!message || !message[0]) message = "Hell2Pomegranate must stop.";
	logf_("stop: %s", message);

	CFStringRef header = CFStringCreateWithCString(NULL, "Hell2Pomegranate", kCFStringEncodingUTF8);
	CFStringRef body = CFStringCreateWithCString(NULL, message, kCFStringEncodingUTF8);
	CFStringRef button = CFStringCreateWithCString(NULL, "OK", kCFStringEncodingUTF8);
	if (header && body && button) {
		CFOptionFlags response = 0;
		CFUserNotificationDisplayAlert(0, kCFUserNotificationStopAlertLevel, NULL, NULL, NULL, header, body, button, NULL, NULL,
			&response);
	}
	if (header) CFRelease(header);
	if (body) CFRelease(body);
	if (button) CFRelease(button);
	abort();
}
