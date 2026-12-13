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

// The awk program that colors the console (#141). The time is gray, and the level tag has the color of its level, as
// in the logger's own console colors (logger.cpp color_for): DEBUG blue, INFO green, WARNING yellow, ERROR red. The
// text of the message has no color. A line starts with one of these headers:
//   loader and mods: [12:46:05.942][WARNING/file.cpp:71] text      time and tag
//   game:            2026-12-13 12:46:06 [MainThread] File.cpp:94   ERR| text      time and DBG|, INFO|, WARN|, ERR|
//   probe:           12:46:05.887 [pid 54432] text      time only
// Other lines (Steam, SDL, a Lua stack trace) have no color. It only adds color: the log file does not change. The
// text goes in single quotes in the script, so it has no single quote.
const char *const h2_console_colors =
	"BEGIN {\n"
	"\tgray = \"\\033[90m\"; reset = \"\\033[0m\"\n"
	"\tlevel[\"DEBUG\"] = \"\\033[34m\"; level[\"DBG\"] = \"\\033[34m\"\n"
	"\tlevel[\"INFO\"] = \"\\033[32m\"\n"
	"\tlevel[\"WARNING\"] = \"\\033[33m\"; level[\"WARN\"] = \"\\033[33m\"\n"
	"\tlevel[\"ERROR\"] = \"\\033[31m\"; level[\"ERR\"] = \"\\033[31m\"\n"
	"}\n"
	"{\n"
	"\tline = $0\n"
	"\tif (match(line, /^\\[[0-9:.]+\\]\\[[A-Z]+\\/[^]]*\\]/)) {\n"
	"\t\thead = substr(line, 1, RLENGTH); text = substr(line, RLENGTH + 1)\n"
	"\t\tsplit(head, part, \"]\")\n"
	"\t\ttime = part[1] \"]\"; tag = substr(head, length(time) + 1)\n"
	"\t\tname = substr(tag, 2); sub(/\\/.*/, \"\", name)\n"
	"\t\tline = gray time reset ((name in level) ? level[name] tag reset : tag) text\n"
	"\t} else if (match(line, /^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9:]+/)) {\n"
	"\t\ttime = substr(line, 1, RLENGTH); rest = substr(line, RLENGTH + 1)\n"
	"\t\tif (match(rest, /[A-Z]+[|]/)) {\n"
	"\t\t\tname = substr(rest, RSTART, RLENGTH - 1)\n"
	"\t\t\tif (name in level) rest = substr(rest, 1, RSTART - 1) level[name] substr(rest, RSTART, RLENGTH) reset substr(rest, RSTART + RLENGTH)\n"
	"\t\t}\n"
	"\t\tline = gray time reset rest\n"
	"\t} else if (match(line, /^[0-9][0-9]:[0-9][0-9]:[0-9][0-9][.][0-9]+ \\[pid [0-9]+\\]/)) {\n"
	"\t\tmatch(line, /^[0-9:.]+/)\n"
	"\t\tline = gray substr(line, 1, RLENGTH) reset substr(line, RLENGTH + 1)\n"
	"\t}\n"
	"\tprint line\n"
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
