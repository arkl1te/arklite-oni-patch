# Arklite for Oni

![Screenshot](screenshots/15-more-options-ingame.png)
(See screenshots folder for more...)

Quality-of-life fixes and network multiplayer for [Oni](https://oni.bungie.org/)'s Anniversary
Edition, in one DLL. It patches the game in memory when it starts, so no game file is changed.

Arklite's aim is to be the Oni update that never came.

## Features

### Multiplayer

- **Online for 2 to 8 players**: host from the menu, or join from the server list, even behind a provider's shared address.
- **Join any time**: a warm-up until everyone is ready (F3), and players can join a match in progress.
- **Matches** with time and score limits, sudden death on a tie, a kill feed and a scoreboard (F1).
- **F1 screen** with a scoreboard, votes from a map list with previews, the host's server settings and the server's info.
- **Chat** (Enter) in any language, with commands: type / to list them, Tab completes.
- **Votes** to change the map, kick a player, restart, resync or set the score or time limit (/callvote, then Y or N).
- **Mutators**: Daodan for All, No Weapons, Jamming Guns, One Moveset and more.
- **Spectate** any game, a full one too; /join queues you for the next free place.
- **Music player** (P): pick your own music for the map, in a Winamp-style player only you hear.
- **Dedicated servers**, run from a console.
- **Maps download by themselves**, and a modded level0 comes as a small patch.

### Characters

- **Character selection (F2)**, your mods' characters too, and your name over your head.
- **Move List** on the F1 screen.
- **Barabas regenerates**: crouch, let go, then press Action.

### Options (Options → More...)

- **HUD scaling** (50–300%) and **HUD centering** for wide screens.
- **Bigger menus and mouse arrow** that stay sharp.
- **Rebind every key**.
- **Mouse sensitivity** with a slider or an exact value.
- **Sound, Music and Voice volume**, and an **FPS counter**.
- **Transparent pause menu**, with the music still playing if you like.

### Fixes

- **255 characters at once**: big fights no longer crash.
- **No slowdown from glowing moves** on NVIDIA cards.
- **The sky** seams hidden and no situational gaps at its edges.
- **Tiny strikers** outside the dream lab fixed.
- **Force fields** show one shell, not every layer.
- **The game window stays where you drag it** while Oni loads, on any monitor.

### Tools

- **Photo mode** (F4) in single player, cutscenes included.
- **Screenshots** (F12) anywhere, as PNG, JPEG or BMP; Alt+F12 leaves the HUD out.
- **Crash logs** in `AE/logs/`, the last 50 games kept.
- **Problem reports** sent when an online game breaks, addresses removed (`send=0` under `[reports]` turns them off).

## For modders

- **A folder per custom level** in `GameDataFolder/CustomLevels/`, with its own scripts; the original levels stay untouched.
- **Any level can be a multiplayer map**: IsPlayer characters are the spawn points.
- **Lights that pulse, flicker or break**, with sounds (`vertexlight.bin`).
- **Spinning particles** from Catwalk (`spinparticles.bin`).
- **A floor for the sky**: a sixth sky texture.
- **Kill cameras** in multiplayer (`cm_detach`).
- **255 characters, 255 active, 255 shadows** (up from 128, 64 and 32).
- **Quick testing**: `ARKLITE_AUTOSTART=<folder>` and `ARKLITE_SAVEPOINT=<n>`.
- **Record and replay** a level's input, checked tick by tick.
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

<sub>Arklite is an unofficial fan project, not affiliated with or endorsed by Bungie, Take-Two
Interactive or Rockstar. It contains no Oni code or data: you need your own copy of Oni.</sub>
