# Hell2Pomegranate

**This package is for macOS only.** On Windows, use [Hell2Modding](https://thunderstore.io/c/hades-ii/p/Hell2Modding/Hell2Modding/). Do not install Hell2Pomegranate and Hell2Modding together.

Hell2Pomegranate is a native macOS mod loader for Hades II. It runs Hell2Modding mods on the Steam Mac version of the game. Wine and CrossOver are not necessary.

Hell2Pomegranate is an independent project. It is not developed or supported by the H2M team - issues should be created in the Hell2Pomegranate repo.

## Supported systems

- Apple Silicon Mac
- macOS 13.3 or later
- Hades II from Steam

## Install

**Warning: make a backup of your saves before you install or remove mods.**

Use [h2macmods](https://github.com/The-Black-Lodge/h2macmods) to install Hell2Pomegranate and mods. h2macmods installs Hell2Pomegranate in place of Hell2Modding when a mod needs Hell2Modding.

Do not install this package with r2modman or Thunderstore Mod Manager. They cannot install a Mac library into the game.

## What works

Most Hell2Modding mods that use only Lua work. This includes ImGui menus, mod settings, and lovely patches.

Some parts of the Hell2Modding API do not work on macOS. For the full list, see the [Hell2Pomegranate details](https://github.com/The-Black-Lodge/Hell2Pomegranate/blob/main/docs/details.md#status).

Mods that include Windows `.asi`, `.dll`, or `.exe` files cannot run that code on a Mac. Hell2Pomegranate loads the Lua part of those mods and writes a warning to the log.

## Problems

Report problems on [GitHub](https://github.com/The-Black-Lodge/Hell2Pomegranate/issues). Include the log file from `~/Library/Logs/Hell2Pomegranate/probe.log`.

For a security problem, read the [security instructions](https://github.com/The-Black-Lodge/Hell2Pomegranate/blob/main/SECURITY.md). Do not make the details public.

## Licenses

Hell2Pomegranate uses the MIT License. The `notices` folder and `NOTICE.txt` in this package include the third-party licenses. `LGPL-SOURCE.txt` tells you where to get the source code for the LGPL parts.

Hades II is © Supergiant Games. This project is not affiliated with or endorsed by Supergiant Games.
