# Arklite for Oni

![Screenshot](screenshots/15-more-options-ingame.jpg)
(See [screenshots](screenshots/) folder for more...)

Quality-of-life fixes and network multiplayer for [Oni](https://oni.bungie.org/)'s Anniversary Edition, in one DLL. It patches the game in memory when it starts, so no original file is changed.

Arklite's aim is to be the Oni update that never came.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/X8X1ZD2AD)

## Features

### Multiplayer

- **Online for 2 to 4 players**: host from the menu, or join from the server list.
- **Join any time**: a warm-up until everyone is ready (F3), and players can join a match in progress.
- **Chat** (Enter) in any language, with commands: type / to list them, Tab completes.
- **Votes** to change the map, kick a player, restart, resync or set the score or time limit (/callvote, then Y or N).
- **Mutators**: Daodan for All, No Weapons, Jamming Guns, One Moveset and more.
- **Spectate** any game and join any time.
- **Music player**: (P) to pick your own music for the map in a Winamp-style player only *you* hear.
- **Dedicated servers**, run from a console.
- **Maps download by themselves**, and a modded level0 comes as a small patch.

### Characters

- **Character selection** (F2) with mod support.
- **Move List** detects all possible moves per character chosen.

### Options (Options → More...)

- **HUD scaling and centering** for big screens.
- **Sharpened menus and mouse arrow** when scaling up.
- **Rebind every key**. An option from manually editing `key_config.txt`
- **Mouse sensitivity** with a slider or an exact value.
- **Sound, Music and Voice volume** separation.
- FPS counter
- Transparent pause menu
- Play the music from the level when pausing.

### Fixes

- **About 113 characters at once**: still slow, but no longer crash.
- **No slowdown from glowing moves** on NVIDIA cards.
- The sky seams hidden and no situational gaps at its edges.
- Tiny strikers outside the dream lab fixed.
- Force fields show one shell, not every layer.
- The game window stays where you drag it while Oni loads, on any monitor.

### Tools

- **Photo mode** (F4) in single player, cutscenes included.
- **Screenshots** (F12) anywhere, as PNG, JPEG or BMP; Alt+F12 leaves the HUD out.
- Crash logs in `AE/logs/`, the last 50 games kept.
- Problem reports sent when an online game breaks, addresses removed (`send=0` under `[reports]` turns them off).

## For modders

- **A folder per custom level** in `GameDataFolder/CustomLevels/`, with its own scripts; the original levels stay untouched.
- Any level could be a multiplayer map if there's more than one character with `IsPlayer` set to `true` as spawn points (preferably `konoko_generic` ones).
- **Quick testing**: `ARKLITE_AUTOSTART=<folder>` and `ARKLITE_SAVEPOINT=<n>`.
- **Make lights pulse, flicker or break**.
- **Spinning particles** from Catwalk.
- **A floor for the sky**: a sixth sky texture.
- **Mods in BSL for every level** (`IGMD/global`): new pickups, kick and pickup events, speed boosts, furniture events and mutators. Compatible with multiplayer!
- **255 characters, 255 active, 255 shadows** (up from 128, 64 and 32).
- **Readable crash reports** and **a memory guard** against double frees.

## Install

You need Oni with the [Anniversary Edition](https://oni.bungie.org/) installed. Download
`Arklite-<version>.zip` from the [Releases](../../releases) page and extract it into `Oni/AE/`
(it makes an `Arklite-<version>` folder there). Copying the files alone into the AE folder doesn't
install anything: run the installer. Close Oni, then:

### Windows

Double-click `install.bat`. If Oni is in `C:\Program Files (x86)`, right-click it and choose
**Run as administrator**. Then start Oni with the **Oni Arklite** shortcut it puts on the desktop:
Oni gets twice the memory that way. Started as `Oni.exe`, Oni offers to switch when you join or host a game.

### Linux / macOS (Wine)

```sh
./install.sh
```

It finds the game in the usual Wine, Lutris and Bottles folders. Otherwise, pass the AE folder:
`./install.sh "/path/to/Oni/AE"`.

On Linux and macOS, start Oni from `Oni/AE/` as usual. The main menu now has a **Custom Game** button.

To update, run the new version's installer, and run it again after the AE Installer. `uninstall.bat` or `./uninstall.sh` removes Arklite and keeps your saves.

More details in [TECHNICAL.md](TECHNICAL.md).

---

# Support

This is done purely of my own volition. I saw a potential for a niche and decided to see if I could make it a thing. Support is appreciated, even in a form of a cup of ko-fi.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/X8X1ZD2AD)


<sub>Arklite is an unofficial fan project, not affiliated with or endorsed by Bungie, Take-Two Interactive or Rockstar. It contains no Oni code or data: you need your own copy of Oni.</sub>
