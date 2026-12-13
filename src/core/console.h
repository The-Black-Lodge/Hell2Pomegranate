// The text of the files that open the console window. This only builds text: loader.c saves the files and opens the
// window. Every function returns memory to free(), or NULL if it can't.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Like sprintf, with as much memory as it needs, so a long path is never cut short.
char *h2_format(const char *format, ...) __attribute__((format(printf, 1, 2)));

// Quotes text so that a shell always treats it as plain text. Returns NULL if it has control characters, such as
// new lines. Those could act like keys, because Terminal types the command.
char *h2_shell_quote(const char *text);

// The awk program that colors the error and warning lines in the console. See console.c.
extern const char *const h2_console_colors;

// The script that shows the log until the game closes.
char *h2_console_script(const char *log_path, int game_pid);

// The Terminal settings file that runs the script.
char *h2_console_settings(const char *script_path);

#ifdef __cplusplus
}
#endif
