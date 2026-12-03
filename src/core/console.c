#include "console.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *h2_format(const char *format, ...) {
	char *out = NULL;
	va_list args;
	va_start(args, format);
	int length = vasprintf(&out, format, args);
	va_end(args);
	return length < 0 ? NULL : out;
}

// Copies text, replacing some characters. replace returns the replacement, or NULL to keep the character.
static char *replace_characters(const char *text, const char *(*replace)(char)) {
	size_t size = 1;
	for (const char *c = text; *c; c++) {
		const char *with = replace(*c);
		size += with ? strlen(with) : 1;
	}
	char *out = malloc(size);
	if (!out) return NULL;
	char *end = out;
	for (const char *c = text; *c; c++) {
		const char *with = replace(*c);
		if (with) end = stpcpy(end, with);
		else *end++ = *c;
	}
	*end = '\0';
	return out;
}

static const char *shell_replacement(char c) { return c == '\'' ? "'\\''" : NULL; }

static const char *xml_replacement(char c) {
	return c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : NULL;
}

char *h2_shell_quote(const char *text) {
	for (const char *c = text; *c; c++)
		if ((unsigned char)*c < 0x20 || *c == 0x7f) return NULL;
	char *inner = replace_characters(text, shell_replacement);
	if (!inner) return NULL;
	char *out = h2_format("'%s'", inner);
	free(inner);
	return out;
}

char *h2_console_script(const char *log_path, int game_pid) {
	char *log = h2_shell_quote(log_path);
	if (!log) return NULL;
	char *out = h2_format(
		"#!/bin/bash\n"
		"printf '\\033]0;Hell2Pomegranate console\\007'\n"
		"GAME_PID=%d\n"
		"tail -n +1 -F %s &\n"
		"TAIL=$!\n"
		"while kill -0 \"$GAME_PID\" 2>/dev/null; do sleep 1; done\n"
		"sleep 1; kill \"$TAIL\" 2>/dev/null\n"
		"exit 0\n", // a clean exit closes the window (see the settings file below)
		game_pid, log);
	free(log);
	return out;
}

// Its "when the shell exits" action is "close if the shell exited cleanly" (shellExitAction 1), so the window closes
// with the game (#18). Opening a .terminal file applies those settings to the new window only: no Terminal profile is
// added, and no Automation permission is needed. Terminal types the command into an interactive shell, so "exec"
// replaces that shell with the script: when the script exits cleanly the shell has exited, which is what the
// shell-exit action closes the window on.
char *h2_console_settings(const char *script_path) {
	char *quoted = h2_shell_quote(script_path);
	if (!quoted) return NULL;
	char *script = replace_characters(quoted, xml_replacement);
	free(quoted);
	if (!script) return NULL;
	char *out = h2_format("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		"<plist version=\"1.0\">\n<dict>\n"
		"\t<key>name</key><string>Hell2Pomegranate console</string>\n"
		"\t<key>type</key><string>Window Settings</string>\n"
		"\t<key>ProfileCurrentVersion</key><real>2.07</real>\n"
		"\t<key>CommandString</key><string>exec %s</string>\n"
		"\t<key>RunCommandAsShell</key><false/>\n"
		"\t<key>shellExitAction</key><integer>1</integer>\n"
		"\t<key>columnCount</key><integer>140</integer>\n"
		"\t<key>rowCount</key><integer>36</integer>\n"
		"</dict>\n</plist>\n", script);
	free(script);
	return out;
}
