# 8. No game reports to Supergiant when mods are on

Status: accepted (2026-12-08). Resolves issue #74. Terms are defined in [CONTEXT.md](../../CONTEXT.md).

## Context

The Mac game (build 1.143476) can send three types of report to Supergiant:

- Crash reports. The game links `Backtrace.framework`. `sgg::StartApp` calls the game method `+[Backtrace init]` early in `main()`. This method makes a `BacktraceClient` with a `submit.backtrace.io/supergiant` address and installs crash handlers for SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP and SIGABRT.
- Metrics. The same method turns on Backtrace metrics (`enableWithSettings:`).
- Bug reports. `sgg::App::CheckBugReport` calls `-[AppDelegate launchBugReporter]`. This shows a bug report window that sends to Supergiant's Jira.

A crash or bug in a game with mods is usually a mod problem, not a game problem. Supergiant must not get these reports. Hell2Modding stops the same reports on Windows: it stops Crashpad, the game exception handler and the bug reporter.

Also, the Backtrace crash handlers replaced the Hell2Pomegranate crash handlers (#81). The loader had to install its handlers again.

## Decision

- When mods are on, Hell2Pomegranate replaces `+[Backtrace init]` with a method that does nothing. This occurs when `main()` starts, before the game calls it. Thus the game makes no Backtrace client, installs no Backtrace crash handlers and sends no metrics.
- When mods are on, Hell2Pomegranate replaces `-[AppDelegate launchBugReporter]` with a method that only writes a line in the log.
- Hell2Pomegranate changes only these methods of the game classes. If a method is not found, the log says that it is not stopped. The game still starts.
- When the player turns mods off (`rom_enabled=false`), Hell2Pomegranate does not change these methods. The game sends reports as usual.

## Considered options

- Block the network addresses. This needs a system change, and the reports would stay in the game's queue.
- Change `Info.plist` or the game files. Steam verify would undo it, and it would also change a game without mods.
- Stop the reports only after a crash. The metrics and the crash handlers would still start.

## Consequences

- Hell2Pomegranate crash reports are the only crash reports for a game with mods.
- The bug reporter does not open when mods are on. To report a game bug to Supergiant, turn mods off first.
- The log has one line that tells if each report type is off.
- `NSPrincipalClass` stays `Backtrace.BacktraceCrashExceptionApplication`. Without a `BacktraceClient`, it has no client to send a report to. Make sure in the game that no Backtrace connection occurs.
