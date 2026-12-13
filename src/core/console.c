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

// The awk program that colors the console (#141). Error lines are red, and warning lines are yellow. A line starts with
// one of these headers:
//   loader and mods: [12:46:05.942][WARNING/file.cpp:71] text
//   probe:           12:46:05.887 [pid 54432] text
//   game:            2026-12-13 12:46:06 [MainThread] File.cpp:94   ERR| text
// A line without a header continues an error or a warning only if it is "stack traceback:" or starts with a space or
// a tab, as a Lua stack trace does. Other lines without a header (Steam, SDL) have no color. It only adds color: the
// log file does not change. The text goes in single quotes in the script, so it has no single quote.
const char *const h2_console_colors =
	"BEGIN { red = \"\\033[31m\"; yellow = \"\\033[33m\"; reset = \"\\033[0m\"; color = \"\" }\n"
	"{\n"
	"\tlogger = $0 ~ /^\\[[0-9:.]+\\]\\[[A-Z]+\\//\n"
	"\tgame = $0 ~ /^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9:]+ \\[/\n"
	"\tprobe = $0 ~ /^[0-9][0-9]:[0-9][0-9]:[0-9][0-9][.][0-9]+ \\[pid [0-9]+\\]/\n"
	"\tif (logger || game || probe) {\n"
	"\t\tcolor = \"\"\n"
	"\t\tif ((logger && $0 ~ /^\\[[0-9:.]+\\]\\[ERROR\\//) || (game && $0 ~ / ERR[|]/)) color = red\n"
	"\t\telse if ((logger && $0 ~ /^\\[[0-9:.]+\\]\\[WARNING\\//) || (game && $0 ~ / WARN(ING)?[|]/)) color = yellow\n"
	"\t} else if ($0 !~ /^stack traceback:/ && $0 !~ /^[ \\t]/) color = \"\"\n"
	"\tif (color != \"\") print color $0 reset; else print\n"
	"\tfflush()\n"
	"}\n";

// With color, tail sends its lines to awk through a pipe. With NO_COLOR set, there is no awk. When the game closes, the
// script stops its own child processes (pkill -P), so it stops tail and awk together. The "Terminated" lines from bash
// go to /dev/null. ("> >(awk)" would keep $! as tail, but it needs /dev/fd, which the test sandbox blocks.)
char *h2_console_script(const char *log_path, int game_pid) {
	char *log = h2_shell_quote(log_path);
	if (!log) return NULL;
	char *out = h2_format(
		"#!/bin/bash\n"
		"printf '\\033]0;Hell2Pomegranate console\\007'\n"
		"GAME_PID=%d\n"
		"if [ -n \"$NO_COLOR\" ]; then\n"
		"\ttail -n +1 -F %s &\n"
		"else\n"
		"\ttail -n +1 -F %s | /usr/bin/awk '%s' &\n"
		"fi\n"
		"while kill -0 \"$GAME_PID\" 2>/dev/null; do sleep 1; done\n"
		"sleep 1; exec 2>/dev/null; /usr/bin/pkill -P $$\n"
		"exit 0\n", // a clean exit closes the window (see the settings file below)
		game_pid, log, log, h2_console_colors);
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
