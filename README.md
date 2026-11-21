# Arklite for Oni

![Screenshot](screenshots/15-more-options-ingame.png)
(See screenshots folder for more...)

Quality-of-life fixes and network multiplayer for [Oni](https://oni.bungie.org/)'s Anniversary
Edition, in one DLL. It patches the game in memory when it starts, so no game file is changed.

Arklite's aim is to be the Oni update that never came.

## Features

- **Network multiplayer** for 2 to 4 players (as many as the map has spawn points). Host a map from the menu, or join one from the server list, your saved servers or your local network: games on the internet are listed and reached for you, even behind a provider's shared address. Your game never shows anyone's address, so you can stream it. Players fight in a warm-up until enough of them are ready (F3), and anyone can join while a warm-up or match is on; matches have time and score limits (a tie when the time runs out goes to sudden death), a kill feed in the top left corner (who killed whom, and how, in icons), a scoreboard and your character's move list (F1) and chat (Enter; Up brings back what you sent before), which also says when someone enters or leaves the game. Names and chat can be in Spanish, Russian, Japanese or Chinese, typed with any keyboard layout or input method. Type /help in the chat for its commands: /name, /w (whisper), /moves (your character's move list), /t and /t2 (taunts), /sneeze, /i (idle), /clear, /players. **Vote to change the map, kick a player or restart** with /callvote map, /callvote kick or /callvote restart, and answer with **Y** or **N**: the map changes for everyone without hosting again, and a restart takes everyone back to a warm-up, in sync. The other players are predicted, so there's no input delay.
- **Dedicated servers**: host a map without playing it, from the Host page or with `server.bat` / `server.sh`. Oni's window goes away and a console takes the commands: talk to the players, list them, kick or ban, start the match, change the limits.
- **Pick your character with F2**, from Konoko to Mad Bomber, and the characters your mods add (Hanako, Naomi, Janice, RAYMAN...), with their outfits and colors. Type your name there too, and it shows over your head.
- **Barabas can regenerate** when you play him: crouch, let go of crouch, then press Action.
- **Custom Game** on the main menu lists every custom level. Play it alone or host it. Joiners who don't have the map download it from the host, and a host whose AE mods changed level0 sends joiners only what differs, as a small patch (a 197 MB modded level0 comes as 7.5 MB), kept apart from their own files. The Host page lets you switch the map, shows how much a new player without mods will download and which mods you have installed, has **Mutators** in Unreal Tournament's style (double-click to move one between Available and Enabled): allow Mutant Muro, Shinatama and Hasegawa, or Mini Striker (they're left out of the character menu otherwise), Daodan for All (overhealed, everyone gets Konoko's Daodan power), No Weapons, a Screaming Cannon whose cell flies twice as fast, a Plasma Rifle that fires twice as fast, a Super Ball Gun whose ball flies twice as fast, Bombs For Days (everyone dies as the Mad Bomber does), Jamming Guns (your gun may jam: reload it, maybe drop it, to fix it), or One Character (each match picks one character for everyone), and sets a message of the day that every player who enters sees in the chat. **Double-click a blue map to host it.** The Join page shows the selected server's mods and how much you'd download to join it, and **Spectate** watches a game, a full one too, without anyone waiting for you.
- **HUD scaling** from 50% to 300%, and stays (almost) sharp. The stock HUD gets tiny at high resolutions.
- **More options** in Options → **More...**, with tabs for Display, Audio, Gameplay, Input, Controller and Other. Every change is saved at once; a new resolution waits for **Apply** on the Display tab. **Reset All** puts the defaults back. A toggle under Other opens this page straight from the menus, skipping the original one.
- **Player 2's controller** in Options → More... → Controller: which controller, aim speed, vertical aim, dead zone, Invert Y, fine aim, left-handed sticks, and every button rebindable.
- **Rebind every key** in Options > More... > Input, Arklite's own too (F2, F3, F4, F12, chat, votes). Click a key, press the new one.
- **HUD Centering** in Options > More... > Display: from the corners (0%) to the two rings side by side in the middle (100%), handy on wide screens. The default, 4:3, puts the rings where a 4:3 screen would have them. The multiplayer corners (score, kill feed, chat, FPS) come in with them.
- **Multiplayer text grows with the resolution**: as it was at 1050 pixels tall, bigger above, smaller below.
- **Sound, Music and Voice volume bars**, with all character speech and taunts on Voice.
- **An FPS counter**, off by default, in Options > More... > Display.
- **A bigger mouse arrow in the menus**: Cursor Scale in Options > More... > Display, 50% to 400%.
- **Bigger menus**: Menu UI Scale in Options > More... > Display, in steps of 25%, as big as the screen fits (225% at 1920x1080). Text is drawn in Tahoma at the bigger size, pictures are redrawn at twice their size, so diagonal lines stay thin and smooth, and background art is scaled smoothly with AMD FidelityFX Super Resolution 1 (both can be turned off under Other).
- **Mouse sensitivity** in Options > More... > Input: a slider from 0.10 to 4.00, and a box beside it for any exact value, higher or lower (1.000 is Oni's own speed).
- **Mouse wheel in the menus**: it scrolls lists, moves the slider under the cursor and turns the pages of the F1 screen.
- **Transparent pause menu**, and the level music keeps playing behind it if you like, fading out when you leave.
- **255 characters**, all active at once, so big fights no longer crash the game.
- **No more slowdown from glowing moves on NVIDIA cards**: Muro's combos and the ninjas' special moves used to drop the game from 170 FPS to 10-15, because every glow asked the graphics card about itself one at a time. Now one question a frame answers them all, and they look exactly the same.
- **Fixed skybox** along the edges of the sky, and no black gaps in its corners on wide screens.
- **Fixed tiny strikers** outside the dream lab.
- **Force fields show one shell**, its front only, instead of every layer of it glowing through.
- **Photo mode with F4** in single player, cutscenes included: the game freezes and the camera flies free or circles a character, with tilt (Q/E), zoom (mouse wheel) and a settings panel on Tab: field of view, flight speed, hiding the HUD or your character, a thirds grid, cinema bars and a button that steps the game one frame. F4 again puts everything back as it was. It doesn't work in multiplayer.
- **Screenshots with F12**, anywhere: in a level, in the menus or while a level loads. They're saved in `AE/screenshots/` as PNG, JPEG or BMP (Options > More... > Other), and you hear the game-saved sound when one is done. Oni's own screenshot key does the same: bind one in Options > More... > Input.
- **A crash log** in `AE/logs/`, dated, with the last three games kept, for when something goes wrong.
- **Problem reports**: when a network game goes out of sync, a player drops, Oni crashes or Oni's memory gets damaged, Arklite sends its log (and the game's state around a desync) to the Master Server so the bug can be found. Addresses, chat and your folders are taken out first; the players' names stay. Turn it off with `send=0` under `[reports]` in `AE/Arklite.ini`.

Everything is in Options → **More...** and in the **Custom Game** menu. Press F1 in a match for the scoreboard, and F2 to change character. Press F4 in single player for photo mode.

## For modders

- **A folder per custom level.** Drop it in `GameDataFolder/CustomLevels/`. A level doesn't need its own level number, and its files never replace the original levels. It can bring its own BSL scripts (`IGMD/`) and up to 8 plugin `.dat` files.
- **Dynamic vertex lighting.** Lights pulse, flicker or break down, from a `vertexlight.bin` next to the level, and can play a sound on each pulse or failure.
- **Spinning particles.** Particles in a Catwalk level's spinning groups turn with the group, from a `spinparticles.bin` next to the level.
- **A floor for the sky.** A sky with a sixth texture draws it under the box.
- **Kill cameras in multiplayer.** A level's `cm_detach` keeps only the dead player's camera in place, until they respawn.
- **255 characters, 255 active, 255 shadows**, up from 128, 64 and 32.
- **Multiplayer maps from any level.** Every character with the IsPlayer flag is a spawn point, and each weapon or power-up can set its own respawn time (force fields and phase cloaks always come back after 60 seconds).
- **Maps travel by themselves.** A joiner whose map differs or is missing gets the host's copy.
- **Jump straight in for testing.** `ARKLITE_AUTOSTART=<folder>` starts a level from the command line, and `ARKLITE_SAVEPOINT=<n>` starts it at a save point.
- **Record and replay** a level's input, with every tick checked against the recording.
- **Crash reports you can read.** The registers and the stack values that point into Oni, Daodan or Arklite.
- **A memory guard.** A block of memory Oni frees a second time is left alone instead of crashing the game, and the log says who freed it before.

## Install

You need Oni with the [Anniversary Edition](https://oni.bungie.org/) installed. Download
`Arklite-<version>.zip` from the [Releases](../../releases) page and extract it into `Oni/AE/`
(it makes an `Arklite-<version>` folder there). Copying the files alone into the AE folder doesn't
install anything: run the installer. Close Oni, then:

### Windows

Double-click `install.bat`. If Oni is in `C:\Program Files (x86)`, right-click it and choose
**Run as administrator**.

### Linux / macOS (Wine)

```sh
./install.sh
```

It finds the game in the usual Wine, Lutris and Bottles folders. Otherwise, pass the AE folder:
`./install.sh "/path/to/Oni/AE"`.

Start Oni from `Oni/AE/` as usual: the main menu now has a **Custom Game** button.

To update, run the new version's installer, and run it again after the AE Installer. `uninstall.bat` or `./uninstall.sh` removes Arklite and keeps your saves.

More details in [TECHNICAL.md](TECHNICAL.md).

---

<sub>Arklite is an unofficial fan project, not affiliated with or endorsed by Bungie, Take-Two
Interactive or Rockstar. It contains no Oni code or data: you need your own copy of Oni.</sub>
