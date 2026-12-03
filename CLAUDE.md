# Hell2Pomegranate

A fully independent project to build a macOS mod loader for Hades II. It is not a fork of Hell2Modding and shares no code history with it. Agent config, skill config, and tickets all live here.

Use [docs/writing-style.md](docs/writing-style.md) for all documentation, app text, issues, and commit messages. Use the rules of ASD-STE100. Do not use em dashes or decorative language.

## Hell2Modding is reference only

Use Hell2Modding (SGG-Modding/Hell2Modding) only to learn how a working loader is built. Examples: hooking, Lua bindings, and mod loading. It is reading material, nothing more.

- Never edit, build, commit to, or file issues against Hell2Modding.
- Do not assume its code, build system, or dependencies carry over. It is a Windows DLL loader. Decide each piece fresh for macOS and record the reason in an ADR.
- When a design is modeled on Hell2Modding, cite the file you read (path and line), so the reasoning can be checked later.

## Tests

Run `./run-tests` before each commit that changes code. All tests must pass. Add tests for each change. Read [tests/README.md](tests/README.md) first. Automatic tests must not use the game, Steam, or the internet.

## File safety

This software operates on the computers of other people. Do not use recursive deletion in a script. Delete or replace a file only if the code made it and can still identify it. Do not follow links. Add tests for empty, incorrect, and linked paths. If a safety check stops a command, stop and tell the maintainer.

## README

Keep `README.md` short: a summary, the work-in-progress note, credits, and the license. Keep the AI-generated callout at the top. Put all other information in `docs/details.md` and keep it current. When a change affects what works, how to build, or how to install, update its Status and install sections in the same change.

## Agent skills

### Issue tracker

GitHub issues on the private repo `The-Black-Lodge/Hell2Pomegranate` (`gh` CLI), never the Hell2Modding tracker. The wayfinder map is issue #1. See `docs/agents/issue-tracker.md`.

### Triage labels

The five default triage roles as GitHub labels: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: `CONTEXT.md` plus `docs/adr/`, both created lazily when needed. See `docs/agents/domain.md`.
