Everything the [README](README.md) leaves out: what's needed, what the installer does, every
setting, and how custom levels, player 2 and network games work.

## Requirements

- **Oni**, the retail PC version, installed. Arklite was made against the `Oni.exe` that AE
  installs (sha256 `363cf09684ca6b729b62f22f90701d7ebf9a33778e55b191f5040bccdcdd013d`); with
  another one, any patch that doesn't match is skipped.
- **Oni Anniversary Edition** (AE 7, AE Installer 2) with its **Daodan DLL** (v4.1), installed
  in `Oni/AE/`. Daodan is what loads Arklite. Get AE from <https://oni.bungie.org/>.
- **Windows**, or **Linux/macOS with Wine**. Arklite is a 32-bit Windows DLL, like Oni.
- Optional: an **XInput gamepad** (Xbox controller or compatible) for player 2.

## Install

1. Download `Arklite-<version>.zip` from the [Releases](../../releases) page and extract it
   anywhere (into `Oni/` or `Oni/AE/` works best: the installer finds the game on its own).
   Extracting alone installs nothing: the game only sees Arklite once the installer has run.
2. Close Oni.
3. Run the installer:
   - **Windows**: double-click `install.bat`. If Oni is in a protected folder such as
     `C:\Program Files (x86)`, right-click it and pick **Run as administrator**. If it can't find
     the game it asks for the AE folder; you can also pass it: `install.bat "D:\Games\Oni\AE"`.
   - **Linux/macOS (Wine)**: `./install.sh`, or `./install.sh "/path/to/drive_c/Program Files (x86)/Oni/AE"`.
     Without a path (or `ONI_AE_DIR`) it looks next to itself, in `~/.wine`, `~/Games/*` and Bottles
     prefixes, and in `~/Games/Oni/AE` and `~/Oni/AE`.
4. Start Oni. On Windows, with the **Oni Arklite** shortcut the installer puts on the desktop
   (`AE/Oni-4GB.exe`, below); on Linux/macOS from `Oni/AE/` as usual, or with `AE/Oni-4GB.exe`. The main menu has a
   **Custom Game** button, and the newest `AE/logs/Arklite_<date>_<time>.log` lists what was patched.

The installer puts these files in `AE/`:

| File | What |
| --- | --- |
| `Arklite.dll` | The mod. |
| `realbink.dll` | Arklite's 3.5 KB loader. Daodan loads a DLL by this name, so the loader takes it. The zip carries it as `arklite_loader.dll`, so extracting the zip into `AE/` can't overwrite AE's own `realbink.dll`. |
| `Oni-4GB.exe` | A copy of your `Oni.exe` with one flag in its header set, "large address aware". `Oni.exe` doesn't have it, so Windows (and Wine) give Oni 2 GB of memory; the copy gets 4 GB on 64-bit Windows and under Wine. Loading an 8-player match could use up 2 GB. `Oni.exe` itself is never changed. The installer makes the copy from your own `Oni.exe` at every install, only when it's the one Arklite was made for (the sha256 above), and on Windows puts an **Oni Arklite** shortcut to it on the desktop. The AE Installer's **Run Oni** still starts `Oni.exe`: from it, the Join page's **Play** and **Spectate** and the Host page's **Host** first ask, in a **Network game** popup, "The game will now switch to 4GB limit". **OK** closes Oni and opens `Oni-4GB.exe`, which joins the same server, or hosts the same map with the same settings, on its own; **Cancel** stays on the page. **Dedicate** doesn't ask. No popup when Oni already has 4 GB or there's no `Oni-4GB.exe`. The first time `Oni-4GB.exe` hosts or joins a game, Windows asks whether to let it through the firewall, as it did for `Oni.exe`: allow it. `server.bat` and `server.sh` start it when it's there. |
| `bink_orig.dll` | AE's original `realbink.dll` (the Bink video DLL), renamed. The loader forwards Bink calls to it. It isn't part of the download: the installer renames your own copy. If that copy was overwritten (an Arklite zip of 0.4.0 or older extracted straight into `AE/`), the installer takes Bink from the AE Installer's Daodan package or `Oni/binkw32.dll`, the same file. |

It also makes `AE/GameDataFolder/CustomLevels/` and, the first time, copies `AE/persist.dat`
(your saves and settings) to `AE/persist.dat.before-arklite`.

**Updating**: run the new version's installer over the old one. **After running the AE
Installer**, run Arklite's installer again: the AE Installer may put the original
`realbink.dll` back, and Oni then starts without Arklite (nothing breaks).

## Uninstall

- **Windows**: double-click `uninstall.bat` (as administrator if Oni is in `Program Files`).
- **Linux/macOS (Wine)**: `./uninstall.sh` (or with the AE folder's path).

Without a path, the uninstaller looks in the same places as the installer.

This removes `Arklite.dll`, `Oni-4GB.exe` and the **Oni Arklite** desktop shortcut (Windows), puts the
original `realbink.dll` back and removes `CustomLevels/` if it's empty. Your settings (`AE/Arklite.ini`) and logs (`AE/logs/`) are kept; pass
`/purge` (Windows) or `--purge` (Linux/macOS), before any path, to remove them too. Custom
levels, their saves (`AE/saves/`), recordings (`*.akr`), `persist.dat` and
`persist.dat.before-arklite` are never removed.

To uninstall by hand: close Oni, delete `AE/Arklite.dll`, `AE/Oni-4GB.exe` and `AE/realbink.dll`, then
rename `AE/bink_orig.dll` to `realbink.dll`.

## Settings

Options > More... (as soon as a value changes) writes `[options]`, `[volume]`, `[keys]`, `[screenshots]`, `[players]`
(every `p2_` key but `p2` and `p2_name`: the Controller page), `[hud] lagometer` and `[multiplayer] original_cloak_shader`, and
Oni's own key bindings to `key_config.txt` (only the lines that changed). A new resolution waits for **Apply** on the
Display tab; **Reset All** puts every default back. The rest is only in the file. Edit
`AE/Arklite.ini` with Oni closed:

| Section | Key | Default | What |
| --- | --- | --- | --- |
| `[options]` | `hud_scale` | 100 | HUD scale in percent, 50–300 |
| | `hud_center` | `4:3` | HUD Centering: `4:3` puts the rings where a 4:3 screen of the same height has them (no change on 4:3 or narrower screens), or a percentage, 0–100 in steps of 5: 0 leaves the rings in the bottom corners, 100 puts them side by side in the middle. The score, time, FPS, kill feed and chat move in too, each stopping short of the middle. On the slider, 4:3 is the step nearest to it, labelled "4:3" |
| | `pause_background` | 33 | Opacity of the black behind the pause menu, 0–100 |
| | `pause_music` | `keep` | `keep` (level music goes on, and fades out over 1.5 s when Quit, New Game, Load Game or Custom Game leaves the level), `theme` (original menu theme) or `silence` |
| | `show_fps` | 0 | 1: FPS counter in the top right corner, refreshed every 6 frames |
| | `skip_stock_options` | 0 | 1: Options in the main and pause menus opens Arklite's page at once (Oni's opens hidden and closes with it) |
| | `menu_scale` | 100 | Menu UI Scale: the menus' size, 100–400% in steps of 25 (Options > More... > Display). Used up to the biggest step at which 640 x 480 fits the screen; a new value takes effect when the mouse button is let go |
| | `menu_redraw` | 1 | 1: scaled menu pictures are redrawn at twice their size before scaling, so diagonal lines step a pixel at a time instead of in 2 x 2 blocks; 0: each texel is just doubled (Options > More... > Other) |
| | `menu_smooth_pictures` | 1 | 1: scaled background pictures (the menus' and the level splash's tiled TXMB pictures) are put together whole and scaled with FidelityFX Super Resolution 1's EASU, so painted art stays smooth and tiles meet without seams; 0: they get the menus' redraw too (Options > More... > Other) |
| | `cursor_scale` | 100 | The menus' mouse arrow, 50–400% in steps of 25 (Options > More... > Display), around its tip |
| | `mouse_sensitivity` | 1.000 | Multiplies the mouse's aiming and turning, 0.001–99.99 (the slider covers 0.10–4.00). Daodan's own `[windows] mousesensitivity` in `daodan.ini` multiplies on top when Daodan reads the mouse (raw input) |
| `[volume]` | `sound`, `music`, `voice` | Overall Volume | 0–100 each; a missing key starts at your old Overall Volume |
| `[keys]` | `screenshot`, `photo_mode`, `chat`, `character_menu`, `ready`, `vote_yes`, `vote_no`, `music_player` | `fkey12`, `fkey4`, `enter`, `fkey2`, `fkey3`, `y`, `n`, `p` | Arklite's own keys, by Oni's key names (as in `key_config.txt`: `fkey9`, `leftshift`, `t`...); `none`: no key. Keyboard keys only. Oni's actions stay in `key_config.txt` |
| `[screenshots]` | `format` | `png` | `png`, `jpeg` or `bmp`: F12, the screenshot key and record_screen's frames (a `/bug` report's shot is always a PNG) |
| | `quality` | 9 | JPEG quality, 1–10 (GDI+'s 10–100) |
| `[players]` | `p2` | 1 | 0: no player 2 |
| | `p2_name` | Player 2 | Player 2's name, shown in the score and over their head |
| | `p2_pad` | 0 | Which gamepad plays player 2, 0–3 |
| | `p2_aim_speed` | 8 | Aim per tick at full right stick |
| | `p2_invert_y` | 0 | 1: invert the right stick's up/down |
| | `p2_vertical_aim` | 50 | Up/down aim speed in percent of left/right, 10–100 |
| | `p2_dead_zone` | 20 | Stick dead zone in percent, 5–50 |
| | `p2_fine_aim` | 1 | 1: the aim stick's curve is squared (fine aim near the center); 0: linear |
| | `p2_southpaw` | 0 | 1: move with the right stick, aim with the left |
| | `p2_button_<a, b, x, y, lb, rb, lt, rt, l3, r3, back, start, up, down, left, right>` | the built-in layout | An action for that button or trigger: `jump`, `crouch`, `punch`, `kick`, `block`, `walk`, `action`, `hypo`, `reload`, `swap`, `drop`, `fire1`, `fire2`, `fire3` or `none` |
| `[net]` | `host` | 0 | 1: host a network game, as `ARKLITE_HOST=1` does. Set it back to 0 for single player |
| | `join` | (empty) | `<ip>[:port]`: join that host, as `ARKLITE_JOIN` does. Empty it for single player |
| | `port` | 27777 | The host's UDP port, if `ARKLITE_HOST` doesn't give one. The Host dialog saves its Port here |
| | `stun`, `stun2` | `stun.l.google.com:19302`, `stun.cloudflare.com:3478` | The public STUN servers your game asks for its internet address (`/ip`, `/punch`), every 25 s while it's in a network game; the second one if the first doesn't answer. Empty both to never ask |
| | `helper` | `51.20.130.46:27780` | The Arklite helper (the Master Server, as the README and the Options page call it; Arklite writes that in a comment under `[net]`): the server list in Join, and introductions that open a host's router for its players (see below). Empty: none. A test build's default is the dev helper, `:27781` |
| | `upnp` | 1 | 1: while this PC hosts, ask the router (UPnP) to forward the UDP port to it, and take the forwarding back when hosting stops. 0: don't; forward the port by hand if players on the internet should join |
| | `record` | 1 | 0: don't record network games to `Arklite-net-host.akr` / `-join.akr`. Only matches of two players with input delay are recorded |
| `[host]` | `listed` | 1 | 0: your game stays off the server list (players who know your address still get introduced) |
| | `max_latency` | 0 | Max latency allowed, in ms (50 at least); 0: off. A player whose round trip to this host stays over it for 10 s is kicked for a minute. Spectators don't count. Slow players already pay for their own ping (see "A slow player pays"), so it's only for a host that wants none at all |
| | `delay` | 0 | 0: no input delay; the other players' input is predicted and the game corrects itself when the real one arrives (rollback). 1 or more: the input delay in ticks (1/60 s each), and the game waits for the other players' input instead. The host's value is used on every PC |
| `[host]` | `name` | New Oni multiplayer game | The server's name in other players' Join list (the Host dialog saves it) |
| | `max_players` | 8 | The Host dialog's last value: players 2 to 8 (3 spectators can join on top, a full server too) |
| | `time_limit` | 10 | Minutes a match lasts; 0: no time limit (the Host dialog saves it) |
| | `score_limit` | 20 | Points that win a match; 0: no score limit. Below 0, e.g. -5: the first player whose score goes down to it wins, by suicides (the Host dialog saves it) |
| | `mutant_muro` | 0 | The Mutant Muro mutator: 1, players may pick Mutant Muro in the character menu (F2); 0, he's left out. The Host page's Mutators save it, and joiners get the host's |
| | `shinatama_hasegawa` | 0 | The same for Shinatama and Hasegawa |
| | `mini_striker` | 0 | The same for Mini Striker (striker_dream_lab, the half-size Striker variation) |
| | `daodan` | 0 | The Daodan for All mutator: every character, overhealed, gets Konoko's Daodan power (stronger blows) and no immunity, the same rules as Konoko's for every character, shown as Daodan particles (Konoko's on women, Muro's on men) |
| | `no_weapons` | 0 | The No Weapons mutator: the map's weapons, ammo, energy cells and force fields and the players' spawn weapons are left out, and players spawn carrying none of them (hypos and phase cloaks stay) |
| | `fast_screamer` | 0 | The Fast Screamer mutator: the Screaming Cannon's cell flies twice as fast |
| | `fast_plasma` | 0 | The Fast Plasma mutator: the Plasma Rifle fires twice as fast |
| | `bombs` | 0 | The Bombs For Days mutator: everyone dies as the Mad Bomber does, a blast three seconds later. With or without it, a bomb's body vanishes when it goes off and leaves a black scorch |
| | `fast_ball` | 0 | The Fast Ball mutator: the Super Ball Gun's ball flies twice as fast |
| | `jamming_guns` | 0 | The Jamming Guns mutator: a player's shot jams the gun 5% of the time (that shot isn't fired, its round stays), but a gun rolls at most once every 0.3 seconds, so a fast gun jams no more often per second of firing than one firing every 0.3 seconds, and holding a gun without firing it never counts. A gun jams at most twice in a magazine: after that it doesn't jam again until a reload fills it (reloading a jammed gun doesn't). A jammed gun clicks instead of firing until it has been reloaded 1 to 3 times and, for 1 jam in 10, dropped once (a drop counts when it lands), in any order; a gun that can't be reloaded wants 1 to 3 drops instead. Reloading a jammed gun only clears the jam: it works with a full magazine and without a clip, uses no clip and adds no rounds. The screen says what's left, in large letters under the crosshair. The jam stays with the gun, whoever picks it up |
| | `one_moveset` | 0 | The One Moveset mutator: each match picks one moveset at random (from every character the F2 menu can show, mods included, those the other mutators allow; characters share one when the game gives a player the same animations for everything a player can do, as Comguy, Griffin, Cop, the Scientist and Civilian do; animations only scripts play, like cutscenes and sitting, don't count), and each player starts the match as a random character and variation with it; the F2 menu shows every character with those moves, and you pick among them as usual for your next respawn. The warm-up is free. One Character cancels it: both can be enabled, and the Mutators popup and the Join page's Contents show it struck through |
| | `one_character` | 0 | The One Character mutator: each match picks one character at random (the F2 menu's game characters and the mods Arklite knows, those the other mutators allow), and everyone plays it from the match's start; the F2 menu shows only it, and you pick among its variations, as usual for your next respawn. The warm-up is free. With One Moveset enabled too, One Character is played and One Moveset is cancelled |
| | `short_grabs` | 0 | The Short Grabs mutator: throws reach 25% less far, so a thrower has to get closer to grab someone. AIs walk in that much closer to throw |
| | `motd` | (empty) | The message of the day: a server line in the chat ("Server MOTD: ...") for each player who enters the game, only them. The host sees it too: a listen host in its chat when the first warm-up starts, a dedicated server on its console at the start and in `status`. The Host page's field saves it; up to 114 characters here, as many as fit in the field there. Empty: none |
| `[servers]` | `count`, `1`, `2`, ... | | The Join list's saved addresses (`<ip or name>[:port]`), kept by + and - |
| `[multiplayer]` | `respawn_delay` | 1.5 | Seconds a dead player waits before an attack button brings them back at a spawn point (in a network game, the host's) |
| | `item_respawn` | 30 | Seconds until a taken weapon or power-up comes back, for items the level doesn't set; 0: never (in a network game, the host's). Force fields and phase cloaks always take 60 |
| | `characters` | every character loaded | The **F2** menu's characters, when you want your own list instead of every character in the game and your mods: class names separated by commas, e.g. `konoko_generic,griffin_generic,ninja_med_1` (at most 96). To pick a character's variations yourself, separate them with `\|`: `konoko_generic\|k3\|k4_A` |
| | `name` | Player | Your name in multiplayer games. You can also change it in the **F2** menu, which saves it here |
| | `cloak_preset` | 0 | 1: a phase cloak shows its wearer the stylized look (5%, ripple, tones, outline, fringes) on their own screen instead of the plain 30% body (see "Phase cloak") |
| `[reports]` | `send` | 1 | 0: never send problem reports (see "Problem reports" under Troubleshooting). Only here, not in Options: Arklite writes a warning above it, since in a 2-player match one PC that doesn't send leaves a bug without its data |
| `[multiplayer]` | `original_cloak_shader` | 0 | 1 (Options > More... > Gameplay, "Use original invisibility shader"): in network games a cloaked player sees their own body as Oni draws it (fading out, the shimmer) instead of Arklite's 30% body. Other cloaked players look the same either way |
| `[singleplayer]` | `use_new_cloak_shader` | 0 | 1: a phase cloak shows its wearer the same look off the network (single player, local Custom Game) as in network games, instead of Oni's shimmer |
| `[music]` | `shuffle`, `repeat`, `playlist` | 0, 1, 1 | The music player's (P) Shuffle, Repeat and playlist buttons, saved as you press them |
| | `unchecked`, `level_unchecked` | (none), 0 | The playlist's unchecked tracks, by name, comma separated (names from other level0s are kept); `level_unchecked` 1: "Level music" unchecked. Saved at each click |
| | `placed`, `x`, `y` | 0 | 1: the player's window where you last dragged it (`x`, `y`: its offset in the menus' 640 x 480 area); 0: centered |
| `[chat]` | `fade` | 10 | Seconds a chat message stays on screen while the chat is closed; 0: they stay |
| `[photo]` | `speed` | 100 | Photo mode's flight speed in hundredths (100 = 1.00 times, 160 units a second), 10–2000 (the panel saves it) |
| | `stop_at_walls`, `pause_sounds` | 1 | Photo mode's panel toggles (it saves them) |
| | `show_hud`, `hide_player`, `thirds_grid`, `cinema_bars` | 0 | The same |

Environment variables, for testing (set them before starting `Oni.exe`):

| Variable | What |
| --- | --- |
| `ARKLITE_AUTOSTART=<folder>` | Opens Custom Game and plays `CustomLevels/<folder>` |
| `ARKLITE_SAVEPOINT=<n>` | With `ARKLITE_AUTOSTART`, starts at save point n (0–9) |
| `ARKLITE_SPAWN=<id>` | With `ARKLITE_AUTOSTART`, Konoko's first spawn in that level is at the player placement with that object id (Catwalk's debug spawn point); played alone only |
| `ARKLITE_RECORD=<file>` | Records the first level played into `AE/<file>` |
| `ARKLITE_REPLAY=<file>` | Replays `AE/<file>` and writes `MATCHED` or `DESYNCED` to the newest `AE/logs/Arklite_<date>_<time>.log` |
| `ARKLITE_HOST=1` | Hosts a network game on UDP port 27777 (or `ARKLITE_HOST=<port>`) |
| `ARKLITE_JOIN=<ip>[:port]` | Joins the host at that address. With `ARKLITE_AUTOSTART` naming a map this PC doesn't have, the host's map is downloaded first, as Join's Play does |
| `ARKLITE_LOG=<file>` | Names the log: `AE/logs/<name>_<date>_<time>.log` (with `ARKLITE_JOIN` the default name is `Arklite-join.log`). Give each extra Oni on one PC its own, e.g. `Arklite-join3.log` |
| `ARKLITE_FLARE_DEPTH=0` | Lens flares test their visibility as stock Oni does (one depth read each, which stalls NVIDIA cards), for comparing |
| `ARKLITE_DECOR_FIX=0` | Decorative particles that only look draw from the game tick's shared effects random numbers again, as before 0.5.0 (two PCs whose particle quality differs then desync at once), for comparing |
| `ARKLITE_MOTION_BLUR_FIX=0` | Motion blur afterimages draw with depth writes, as stock Oni does, for comparing |
| `ARKLITE_SPRITE_ASPECT=0` | Screen-facing sprites (aiming rings, glows, sky stars) are sized for 4:3 as stock Oni does, so they stretch on wide screens, for comparing |
| `ARKLITE_BENCH=<seconds>` | Once a level has run for 5 seconds, times every frame for that long, logs the frame times and closes Oni. `tools/oni-bench.sh` runs it hands off in a private KWin. Each frame's drawing (from the update's end to the end of SwapBuffers, `draws`) is timed too, and each second's means logged; a frame cap or vsync hides both (Mesa: `vblank_mode=0`). With `ARKLITE_PLAYBACK` it times the part played at the game's speed instead, to the recording's end. Problem reports are off for the run, crashes included |

On Windows: `cd "C:\Program Files (x86)\Oni\AE"`, `set ARKLITE_RECORD=test.akr`, `Oni.exe`.

## Custom Game

The button opens the **Join** page. **Join**, **Host** and **Solo** along the top switch pages, and **Back** returns to the main menu.

**Solo** lists every level in `GameDataFolder/CustomLevels/` (Arklite makes the folder at startup
and whenever the list is read, if it's missing, so it's there before the first map) plus any installed level whose
number isn't from the original game, with their save points under them. **Play** (or a double click) plays it alone, with no network at all.

**Host** lists the maps a network game can be hosted on: those with two or more spawn points (Player-flagged
characters). **Host** (or a double click) opens the host settings (map,
server name, port, max players, the mutators, the message of the day; the last ones used are kept; up to 3 more can spectate) and starts the level
as a network game others can join. **Dedicate** starts the map as a dedicated server
(see below). In the text fields, **Enter** or **Esc** confirms what you typed and leaves the field (Esc doesn't close the screen while you're in a field), and **Tab** goes to the next field. Text is selected as in Windows: **Shift** with the arrows, **Home** and **End** (and **Ctrl** for whole words), a double click selects a word, a triple click everything, **Ctrl+A** too.

**Join** lists your saved servers with their name, ping, players and Arklite version, and adds the games hosted on
this PC or your local network by itself (those aren't saved unless you edit their address). Games on the server
list that run another version of Arklite show in gray: you can see them, but only players on that version can join. The line under the list says why: "Can't join: your Arklite is older than v0.8.0" (or newer, and the host's version). Select one to see its name and
version under the list; on the right, **Contents** shows its map, mutators and mods, and **Players** who is in its level (and who is spectating), with what you'd download to join under them. **Play** joins it; if you don't
have its map, Play downloads it. **Spectate** joins it to watch, in one of 3 spectators' places past the players'
(a full server takes spectators too): you fly the camera or follow a player, and no one's game ever waits for your PC.
`/join` makes you a player when a place is free. **+** makes a new entry: type its address (`192.168.1.10`, a
name, and `:port` if it isn't 27777) in **Address**. **-** deletes the selected one. **Refresh** asks every server again at once: games that ended drop off the list.

**Chat**: in a network game (the lobby, the warm-up and the match), press **Enter** to chat; a
gray "Press ENTER to chat" says so whenever the match isn't running. Names and chat can be in Spanish, Russian,
Japanese or Chinese, typed with any keyboard layout or input method. Multiplayer text (chat, score, kill feed) grows
with the resolution: as it was at 1050 pixels tall, bigger above, smaller below. A text field
opens in the lower left, under the messages, both on a light dark background; type and press
**Enter** to send (you hear a locked door) and close it, or **Shift+Enter** to send and keep
typing. **Esc** closes it without sending what you typed, and so does **Enter** with nothing
typed; a gray "ESC: close | ENTER: send" under the field says so. While you type, the keyboard only goes to the chat, but the mouse still turns, aims and
attacks. **Up**/**Down** bring back the lines you sent before (commands too; **Down** past the
newest gives back what you were typing), unless a list of commands shows (below). **Ctrl+Shift+Up**/**Down** (or the mouse wheel, **Page
Up**/**Page Down** a page at a time) scroll the messages; **Left**/**Right** move the cursor, and selecting
and deleting text works as in the menus' text fields. When another player writes, you hear the
game-saved sound, and their message shows over their head (above their name, in a bubble, at
most two lines) for a few seconds. The chat also says, in green and without a sound, when someone
enters or leaves the game. With the chat closed, messages stay on screen for 10 seconds, then fade
(`fade` in `[chat]`).

**Status icons**: an animated icon pops up over another player's head while they type in the chat
(three dots pulsing left to right), type a command, a line starting with `/` (lines scrolling down
like a computer screen), pick a character in the F2 menu (a rocking question mark), or have the F1
screen or the pause menu open (pie, bar and ring charts), have the music player (P) open (music notes
rising and swaying), or are away: their Oni hasn't been the window
in front for 3 seconds (Zs rising, as sleep is drawn; their character plays its busy animation too). Each sits in Oni's blue menu frame at 80%
opacity over 25% black, read from the game's own art. Network games only, and only for players you
could see (on screen, no wall in between, not cloaked); a muted player's typing doesn't show. Above
their name and message when those show. The PCs send each other what their player is doing, never
as game state.

While you have the chat, F2, F1 or the pause menu open, your character also acts it out, standing
where it is: Konoko and the Furies look at their watch, Comguy's family (Thugs, Tankers, TCTF
lites, Ninjas, Griffin, Muro...) talks on the radio, and Strikers, Elites, Barabas and TCTF SWAT go
through their talking and shouting gestures at random. Each body plays an animation made for it,
so the feet stay on the ground. It starts only when your character stands still, and ends at once
when you close the chat or menu, move, or attack (clicking while you type ends it). This one is part
of the game: everyone sees the same animation at the same moment.

**Chat commands**: a line starting with `/` isn't sent, it's a command. Only you see their answers
(in light blue).

Typing `/` lists, right over the field, the commands your line can still become, each with its
arguments and what it does (8 at a time, "+N" for the rest). Past a command's name the list shows
what comes next: `map`, `kick`, `restart`, `resync`, `scorelimit` or `timelimit` after `/callvote`, the players' names after
`/w` and `/callvote kick`, else how the command is used. **Tab** fills in what all of them start
with, then steps through them; **Up**/**Down** step through them too, each one going into the field:
**Up** starts at the one nearest the field, **Down** at the top of the list; both wrap round
through the field, where what you typed comes back. **Enter** on a command that needs more puts it
in the field to go on typing; otherwise **Enter** sends the line as usual. "TAB: complete" joins the
gray line under the field while there's something to complete. A line brought back with **Up**
shows no list until you edit it. Map names aren't listed: the host finds them in its own maps.

| Command | What it does |
|---|---|
| `/help` | Lists the commands |
| `/name New Name` | Changes your name (saved, like typing it in F2); everyone sees "Old is now known as New" |
| `/whisper Name text`, `/w Name text` | Only that player reads it (pink on both screens, no bubble over your head). A start of the name is enough when only one player's name fits |
| `/movelist`, `/moves` | Your current character's moves, the move's name and its input in two columns, without the moves every character has. Read from the character's loaded animations the way the game looks them up, so a mod's set or character gets a list too, its new moves without a name (moves.md lists the game's own characters). Inputs are in a fighting game's notation: P punch, K kick, ↑ ↓ ← → forward, back, left, right, `+` together, `,` one after the other (a line on top says so); Crouch, Jump and Action stay words, and so does the situation before a colon ("Running: P"). `/movelist` adds gray lines on what everyone has and on blocking, `/moves` leaves them out. The chat stays open so you can scroll it |
| `/taunt` or `/t`, `/taunt2` or `/t2` | Plays your character's first taunt, or its rare second one: Konoko's, the Ninja's moonwalk, Tanker's (the taunt key picks one at random, the second seldom) |
| `/sneeze` | Konoko sneezes (her rare idle; other characters have none) |
| `/idle` or `/i` | Plays your character's special idle, one made for its body: Konoko's (also Red, Shinatama), Comguy's (also Griffin, Muro, Thug, Ninjabot), Striker's (also Barabas, Elite, TCTF SWAT), Tanker's. Ninja has none |
| `/clear` | Empties the chat |
| `/ip` | Your internet address and port, as the internet sees your game (for a host behind a shared address, see `/punch`) |
| `/punch 1.2.3.4:5678` | Host: lets in a player from outside your network when they can't reach you. They tell you their address (shown under "Connecting to the host..." or by their `/ip`); your game knocks toward it for 2 minutes |
| `/bug what happened` | Sends the developer the moment you opened the chat (so you can take your time typing): what Oni drew on your screen, your words, every player's ping, the Lag-o-meter's last 128 frames and input packets, and the game's recording so far (with the log and the machine and setup dump, see "Problem reports"). Eight a game. With `[reports] send=0` it's only saved in `AE/logs` |
| `/lagometer`, `/lag` | The Lag-o-meter, after Quake 3's: the upper graph is one bar a frame (blue up: how many ticks the game runs ahead of every player's known input, yellow past 6; red down: a rollback and its depth; gray: a frame that waited for inputs), the lower one a bar per input packet (how many ticks late it came: green up to 2, yellow past that; red the whole height: a packet lost on the way), with each player's ping, the rollbacks a second and the input packets lost in the last 10 seconds above. On again at the next start: `[hud] lagometer=1` |
| `/spectate` | Watch instead of playing: you fly the camera (move and look as usual, jump: up, crouch: down, walk: slow), a click follows the next player (the health and weapon rings show only while you follow one). A joiner moves to a spectator's place, a few seconds of loading: their place is free for someone else, and no one's game waits for their PC any more. The host watches in place |
| `/join` | Play again after `/spectate`, or after joining with Spectate: a few seconds of loading. Your score starts from 0. With every player's place taken, or other spectators waiting already, you go in the queue to play: the chat tells you your place in it, and you join by yourself once you're first and a place is free. `/spectate` leaves the queue |
| `/players` | Everyone in the game with their number: the host gives each internet address a number, from 1, in the order players first come, and keeps it while it hosts (a listen host is 1). Players on one PC or behind one router share it |
| `/callvote map Name` | Calls a vote to change the map: its folder in `CustomLevels` or its name, on the host's PC (no quotes needed, a start of it is enough when only one map fits). The map needs a spawn point for everyone here |
| `/callvote kick Who [reason]` | Calls a vote to kick a player: their name (or a start of it), or their number from `/players`. A number shared by more than one player asks for the name. The host can't be kicked |
| `/callvote restart` | Calls a vote to restart from a warm-up, during a match or a warm-up: every PC reloads the level with new seeds and checks it starts the same, so a game that came apart is back in sync (the console's `warmup`, by vote) |
| `/callvote resync` | While out of sync: calls a vote to go back to the last checkpoint every PC had in sync (one every 2 seconds, up to 12 seconds back) and play on from there, score kept; "FIGHT!" shows again with "Rewound N seconds..." under it. Each resync soon after another goes back one checkpoint further. With none left it's refused: "No more checkpoints available. Bug report sent. You must /callvote restart." ("Bug report sent." only when the host's report went out) |
| `/callvote scorelimit N` | Calls a vote on the score limit from the next match: points, -999 to 999 (0: none, below 0: reached by suicides, as in the Host dialog). The host's saved Host settings stay as they were |
| `/callvote timelimit N` | Calls a vote on the time limit from the next match: minutes, 0 to 999 (0: none). The host's saved Host settings stay as they were |
| `/vote yes`, `/vote no` | Answers the vote (as Y and N do) |
| `\/text` | Sends "/text" as a message, not a command |

**Votes**: `/callvote map`, `/callvote kick`, `/callvote restart`, `/callvote resync`, `/callvote scorelimit` and `/callvote timelimit` start a 30-second vote on every screen, with a loud
buzz (the used-console sound) and on a dark panel, in three rows that keep their places, the first bigger: "Vote now:", what it's
about with what it is now ("Score limit to 7 (now 20)", "Map to Condemned (now StalwartXL)"), and the Yes and No counts
("Yes:2 No:0"). The F1 screen shows the same rows at its bottom. Every answer plays a short blip. Answer with **Y** or
**N** (while the chat is closed), `/vote yes` or `/vote no`, or the Yes and No buttons on the F1
screen; you can change your answer while it's on, and calling a vote counts as your Yes. Only
players vote, never spectators. It ends after 30 seconds, or as soon as everyone answered, and
passes when more than half of the players answered Yes (with 2 players, both); with 3 or more, as many Yes as No
is a tie, which a coin decides. Then "Vote passed" and what changed ("Score limit changed to 7"), with the console's access-granted sound,
its command 3 seconds later; or "Vote failed" and what it was about, with its "access denied"; the counts go. One vote at a
time. A passed map vote changes the map for everyone without hosting again: every PC reloads
into the new map (a player without it, or with another version, downloads the files that
differ), and the warm-up starts once they're all back. A passed kick keeps the player out for 5
minutes ("Voted out for 5 min: reason").

A taunt first puts your character in its fighting stance (taunts belong to it, as with the taunt key). Taunts, the sneeze and idles play only while you stand, every player sees them, and any key stops
them.

 Custom levels don't need a unique level number: each one
gets a free number (31 or lower) when you pick it (a joiner takes the host's). Put each level in its own folder:

```
CustomLevels/<AnyFolderName>/
    level.ini              [level] name=Shown in the list (optional; otherwise the folder name)
                                   source=N, the original level whose saved games a start at a
                                   save point may use when the level has none of its own
                           [textures] levels=4,3,10: the game levels whose textures the map names
    levelN_Final.dat/.raw  any N; other level*.dat files (plugins) in the folder are loaded too,
                           up to 8, except *_tools* files
    IGMD/<level name>/     BSL scripts (optional; otherwise GameDataFolder/IGMD is used)
```

A map doesn't need to contain the game's textures: it can name them, and Arklite loads the levels
in `levels=` from your own `GameDataFolder`, keeping only their textures. Catwalk does this by itself.
A level can't start if one of those files is missing.

A level can bring its own particle classes and ambient and impulse sounds, which stock Oni never set
up for any level but level 0. Textures can be up to 1024x1024.

Catwalk writes these next to the level, and Arklite reads them:

- `vertexlight.bin`: corners whose light pulses, flickers or breaks down. A light can also play an
  impulse sound on each pulse, or when a flicker starts failing, with a pitch range and a seed so
  that lights with the same timing flicker differently. Every PC plays the sound on the same tick.
- `spinparticles.bin`: particles in a spinning group turn with it, in step with the group's
  geometry. Decals stay where they are.
- `texfilters.bin`: textures with moving scan lines or a sweep line over them (texture_filter.c).
  Every frame a GLSL pass draws the texture's own pixels (read back once) with the lines into the
  texture Oni draws with, so walls, decals, furniture and animation frames all show them, lit and
  blended as before. The lines stop while the game is paused. Textures of level 0 get their own
  pixels back when the level ends. Without GLSL or framebuffer objects the textures stay plain.

A sky (ONSK) with a sixth texture draws it as a floor under the box. The game's own skies have
five, so they look as before.

On wide screens the box is drawn bigger, just enough that the camera's near clip never cuts
its corners; at 4:3 it keeps the game's size. It looks the same at any size.

**Kill camera**: on a multiplayer map, a level script's `cm_detach` doesn't move anyone's camera
at once. It marks the player that `chr_is_player` was last asked about, so the script must ask
first, as Level 3's vat does. That player's camera then stays where it is while they're dead, and
cuts to them again when they respawn. The other players' cameras are unaffected.

**Save points**: a custom level's save points are its own, kept in `AE/saves/<folder>.sav`, not in
`persist.dat` (where every custom level would share the same few level numbers). Custom Game lists
them under the level, and Load Game doesn't show them. A copy of level 1 starts in the Warehouse
(save point 1); its Combat Training is listed under it. Saves made in a network game aren't kept.

A level installed the classic way (numbered files in GameDataFolder, such as an AE map) keeps its
save points in `persist.dat`, as the game does; Custom Game lists them under it too, and Load Game
shows the original levels only.

Known gap: what happens when a custom level ends (its "next level") isn't handled yet.

For testing, `ARKLITE_AUTOSTART=<folder>` opens Custom Game and plays that folder as if
clicked, and `ARKLITE_SAVEPOINT=<n>` starts it at save point n (0–9, the level script's
`save_point`): the level's own saved game for it, else the `source` level's from `persist.dat`,
else none (the save point all the same, with a continue `restore_game` ignores: the script sets it up).

### Dedicated server

A dedicated server runs the game for the players without playing in it: Oni's window is hidden,
nothing is drawn, the sound is off, and a console takes your commands: a console window on
Windows, your desktop's own terminal on Linux. Start one with **Dedicate** on the Host page, or
without the menus:

The installer puts `server.bat` and `server.sh` in `Oni/AE`, next to `Oni.exe`.

- Windows: `server.bat <map folder> [port]` in `Oni\AE` (or set
  `ARKLITE_DEDICATED=<map folder>[:port]` and start `Oni.exe -noswitch`).
- Linux (Wine): `./server.sh <map folder> [port]` from `Oni/AE` (or with `ONI_AE_DIR` set).
  `./server.sh --terminal <map folder>` uses the terminal you run it in as the console, for an
  admin over SSH. Oni still opens its window and OpenGL when it starts, so it needs a display:
  your desktop, or `xvfb-run` on a machine without one.

The map is a folder in `GameDataFolder/CustomLevels`. The server name, max players and the limits
are the Host page's last ones (`[host]` in Arklite.ini). A dedicated server takes up to 8 players,
like any host. The map needs a spawn point for each, but the server's own (unused) one counts: the
last player starts from Konoko's placement, so a 2-spawn map takes 2 players and a 3-spawn map 3. The players' screens leave the
server out of their lists, and the match starts when enough of them are ready (F3), as usual.

To play on the server's own PC, start the server first, then Oni as usual, and join it from the
LAN list or at `127.0.0.1`. Daodan refuses to start a second Oni ("There is already an instance of
the game running"): it looks for a window of class and title `ONI `, hidden or not. The server
renames its hidden window to "Oni dedicated server", so it no longer counts. A server started with
`server.bat`, `server.sh` or `ARKLITE_DEDICATED` also skips that check itself, so it starts even
while a game is open; its log is `Arklite-server.log`.

The console prints the time, the chat, players entering and leaving, and each match's start and
result. Commands work with or without a `/` in front. Text without a `/` that isn't a command goes to every
player as a green "Server: ..." line; a `/` and a word that isn't a command answers "Unknown command /word" and
goes to nobody.
**Up**/**Down** bring back earlier lines, **Esc** clears the line (Wine's and Windows' console).
Closing the console window or pressing **Ctrl+C** is the same as `quit`.

On Linux the console opens in your default terminal, not in a Wine window: the one
`xdg-terminal-exec` names, else `$TERMINAL`, else your desktop's (KDE's setting, Konsole, GNOME's
Console or Terminal, and so on). The server writes `Arklite-console.sh` and `Arklite-console.key`
to `Oni/AE` and runs the script; the terminal talks to the server over this PC only
(127.0.0.1, TCP, the game's port number), with the key from the file. The line you type stays
under the output (Python's line editing, with history; without Python, bash's). Closing the last
terminal closes the server. To open another one while it runs: `sh Arklite-console.sh` in
`Oni/AE` (`--here` for the terminal you're in). If no terminal opens within 15 seconds, Wine's
console window comes instead; `ARKLITE_SERVER_CONSOLE=wine` asks for that from the start.

| Command | What it does |
|---|---|
| `help` | Lists the commands |
| `say <text>` | A server message to every player (plain text does the same) |
| `players` | Each player's number, name, id (the `/players` number: one per address, as `/callvote kick` takes it), state (playing, watching, joining, left), score, ping and address |
| `status` | Map, warm-up or match (and the time left), players, limits, port, the message of the day |
| `kick <player> [reason]` | Out for 5 minutes. The player is its number from `players`, or its name. They see "Kicked for 5 min: reason" |
| `ban <player> [reason]` | Out until the server closes |
| `bans` | Who is kicked or banned, numbered, with the address and the time left |
| `unban [who]` | Lets them back in: the number from `bans`, the player's name, the address, or `all`. Nothing needed when only one is out. A player still waiting in the warm-up comes in by itself |
| `admin [player]` | Makes that player an admin: their F1 screen gets the **Admin** page (name, message of the day, Max players, limits, mutators, Restart) until they leave. Without a player: who's an admin (`players` marks them too) |
| `unadmin <player>` | Takes the Admin page away again |
| `map <map>` | Changes the map now, without a vote (its folder or name, as `/callvote map`); the players stay connected and come along |
| `start` | Starts the match now, from the warm-up |
| `warmup` | Ends the match and goes back to a warm-up |
| `timelimit <minutes>`, `scorelimit <points>` | From the next match (0: none; a negative score limit is reached by suicides) |
| `maxplayers <n>` | 2 to 8 |
| `name <server name>` | As the server list shows it |
| `quit` | Says goodbye to the players and closes Oni |

Kicks and bans go by IP address, so a restart doesn't get around them. Players already in the
game from the same address (one router, or a provider's shared address) stay.
`ARKLITE_SERVER_STDIO=1` reads the commands from standard input and writes to standard output
(a pipe or a file) instead of a console window.

## Oni's developer mode

With Oni's developer mode on (the `thedayismine` cheat), Arklite's keys that are developer keys too
do nothing, so the developer keys work: F2 (the character menu), F3 (ready), F4 (photo mode) and
Enter (the chat; the hint says so). Y and N (votes) still work, but not
while Ctrl is held (Ctrl+Shift or Ctrl+Alt with a letter is a developer key). P (the music player) does nothing in developer mode either. F1 and F12 aren't
developer keys and keep working. `/` commands need the chat, so they wait until developer mode is off, and
so does readying up for a match (the lobby says "Developer mode: F3 is off").

Oni's record_screen developer key saves every frame as a PNG
(`AE/screenshots/Oni_<date>_<time>_frame00001.png` on), and `gs_screen_shot_reduce` shrinks those
and the screenshot key's pictures by 2^n.

Alt with F12 (or the screenshot key) saves the level without the UI: no HUD, crosshair, laser
sight, cutscene bars, subtitles, portraits, chat, score, names, console or menus over the level. The
screen keeps its UI. In the menus and on loading screens it saves the whole frame, as F12 does.

## Starting single player after a network game

New Game and Load Game (from the main menu, or from the pause menu during a network game) leave the
network game first, as Custom Game's Play does: no lobby, ready prompt, chat, mutators or host
rules come along, and a host's level0 that this PC switched to for joining is replaced by your own
again as the level loads. To make sure that switch back is always possible, Oni switches to a
host's level0 only while one more switch is left after it (3 per run, then Oni needs a restart).

## Photo mode

F4 in a single-player level, cutscenes included, freezes the game and frees the camera. F4 again (or Esc) leaves, and everything goes back as it was: the camera (in whatever mode it was, a cutscene's included), the field of view, the HUD, the sounds. It refuses in network games (the lobby included), with a player 2 on a multiplayer map, and while `ARKLITE_RECORD` or `ARKLITE_REPLAY` is on; `AE/logs` says `photo: not in multiplayer` when F4 was refused.

| Key | Free fly | Orbit |
| --- | --- | --- |
| Mouse | Look | Circle the character |
| Movement keys (WASD) | Fly along the view | Closer / farther, circle left / right |
| Jump / Crouch | Up / down | Raise / lower the point it circles |
| Walk key or Ctrl | Slower (a quarter) | Slower |
| Q / E | Tilt left / right | Tilt |
| R | Level the horizon | Level |
| Mouse wheel | Zoom (field of view, 2.5 degrees a notch; 0.5 with Walk or Ctrl) | Zoom |
| F | Orbit the character nearest the middle of the screen | Back to free fly |
| Left / right click | | Next / previous character |
| Tab | Settings panel | Settings panel |

The panel (Tab, Esc or Resume close it; the game stays frozen behind it and the field of view and tilt change as you type them):

- **Camera**: Free fly or Orbit (and whom it orbits), Field of view in degrees (vertical, 5 to 120; Oni's is 45), Flight speed (0.10 to 20.00 times), Tilt in degrees, Stop at walls (the camera slides along walls as a spectator's does).
- **Picture**: Show HUD (off: no HUD, crosshair, laser sight, subtitles or speaker portraits), Hide player, Thirds grid (left out of screenshots), Cinema bars (2.39:1), Pause sounds (the music plays on).
- **Next Frame** runs one game tick (1/60 s) with no input from you. These ticks are real game time and aren't taken back when photo mode ends.
- **Screenshot** closes the panel and saves the picture as F12 does, without the panel or the key hints. F12 works in photo mode too; the key hints shown for 6 seconds after F4 or the panel never end up in a screenshot.
- **Reset Camera** puts the camera back where photo mode began. **Exit Photo** leaves photo mode.

A cutscene's letterbox bars are hidden in photo mode (Cinema bars draws your own). The panel's toggles and the flight speed are kept in `[photo]`; the field of view and tilt start from the game's every time.

## Music player

P in a multiplayer level (a network game, its lobby and warm-up included, or a player 2 on a
multiplayer map) opens a music player over the game, in the layout of Winamp's main window and
playlist. It changes the music only for you: nothing goes to the other players. P does nothing
in developer mode, and your character stands still while the player is open, as with F2.

- **Playlist**: "Level music" (whatever the map plays, as without the player) and every music
  track loaded: Oni's soundtrack and atmospheres (`mus_` and `atm_` names), the main theme
  (`main_menu_win`), any other track a map played this session, and every track the scripts on
  your PC play as music (`sound_music_start`, read at startup from `IGMD` and `CustomLevels`, and
  from a map's folder when it's downloaded), so mods' music in level0 is listed on every map.
  Tracks whose sound isn't in your level0 (cut content) aren't listed. Each shows its length: its intro and every part of its
  loop once.
- **Playing a track** silences the map's own music, which goes on unheard, so the map's scripts
  run as on every other PC. **Eject** (or "Level music") gives you the map's music back.
- **Repeat** (on by default) loops the track, as Oni does; off, the next track starts when one
  has played its length (with **Shuffle**, a random one), so the playlist plays on.
- **Stop** silences the music, the map's too; **Pause** stops it where it is.
- Each playlist entry has a **checkbox**: unchecked, Next, Previous, Shuffle and the playlist
  playing on skip it (its name dims); a double click or Enter still plays it. Nothing else
  checked: Next plays the one heard again, or the map's music. Saved as you click.
- The **volume** is Options' Music volume.
- The choice stays for the rest of the session, through restarts and map changes.

| Key or mouse | What |
| --- | --- |
| Z / X / C / V / B | Previous, Play, Pause, Stop, Next (Winamp's keys) |
| S / R | Shuffle / Repeat |
| Arrows, Page Up/Down, Home, End | Select in the playlist; Enter plays it |
| Double click | Play that track |
| Click a checkbox, Space | Check or uncheck the track (Space: the selected one) |
| Wheel, scroll bar | Scroll the playlist |
| Drag a title row | Move the window |
| P or Esc | Close |

## Player 2

Place a second character with the **IsPlayer** flag in the map (in Catwalk, copy the player
start and give it another name). Konoko stays player 1 on keyboard and mouse; the other one is
player 2, on the first XInput gamepad. The camera follows Konoko.

| Gamepad | Action |
| --- | --- |
| Left stick | forward, backward, step left, step right |
| Right stick | aim |
| A / B / X / Y | jump / crouch / punch / kick |
| RT / LT / R3 | fire1 / fire2 / fire3 |
| RB / LB / L3 | action / walk / block |
| Back | hypo |
| D-pad up / left or right / down | reload / swap / drop |
| Start | nothing (there is no pausing) |

Without a gamepad (or when XInput doesn't load), player 2 stands still, but the game is still a
multiplayer game.

**Barabas regenerates** when a player plays him, in any game: crouch, let go of crouch, then press
Action. While he holds the pose he heals 8% of his maximum health a second, up to the maximum, and
the mouse still looks around. Any movement, attack or other action key ends it, and so do Action
again or taking hits worth 5% of his maximum health. Only characters with a regeneration
animation (Barabas) can do it.

A game with player 2 is a **multiplayer game**, and in one:

- **Auto-aim is off**, as it will have to be over the network, where each player sees
  different characters.
- **Melee auto-facing is narrower**: an attack started on the ground turns you toward an opponent
  only within 30 degrees to either side of the attack's direction (Oni: 90), and never toward a
  cloaked player (while the cloak hides them: all but its last 2 seconds). Throws are as in Oni.
- **An interrupted reload drops its clip**: knocked down, disarmed, killed, or the reload otherwise
  cut short before the new rounds go in, the ammo clip or energy cell it used falls to the floor,
  where anyone can pick it up (Oni loses it).
- **Nothing pauses**: the game keeps running behind the pause menu and behind the help and
  objectives screen (F1), and F1 doesn't turn the sound down. A console's text page opens only
  for the player who used the console, and the game goes on behind it too.
- **Esc always works** in a network game, even while the game stands "Waiting for" another
  player: it opens the pause menu, whose Custom Game button hosts or joins another game (Join
  can take the same host again). A player who stops answering is dropped after 10 seconds, or
  after 4 seconds in a game of 5 or more players, and a joiner whose host stops answering goes
  back to its own warm-up.
- **Players respawn**: 1.5 seconds after dying (`respawn_delay`), a dead player presses an
  attack button (punch, kick or any fire) to come back at a spawn point, with the starting
  health and weapon of their placement. The body stays as a corpse for 25 seconds, and at most
  6 corpses (players' and AIs') lie about at once: the oldest goes when another comes. On custom levels a particle
  effect and sound mark the spot; they're built from your own level 0 and left out if it isn't
  the one they were made from.
- **Items respawn**: a weapon or power-up placed in the level comes back at its spot 30 seconds
  after someone takes it (`item_respawn`), with a spark and a zap sound. A level made in Catwalk
  can set the time per item (its **RespawnTime** field); 0 means it never comes back. Force
  fields and phase cloaks always take 60 seconds (unless the level says never).

On a **multiplayer map** (two or more IsPlayer characters, see below), also:

- **F2 picks your character**: a menu over the running game shows a portrait of every character
  in the game and in your mods (Hanako, Naomi, Janice, BGI Sarai, RAYMAN, Dragon Unit...; mod
  characters have their own **Mods** section), with a big picture of the one you're on beside
  them. Pick one with the arrow keys or the mouse and choose it with Enter or a click on its
  portrait or on the big picture (F2 or Esc closes the menu). If they don't all fit on screen,
  the mouse wheel or the arrows scroll the list. In the warm-up (and alone) you change at once, wherever you are,
  keeping your health, weapons and items ("Playing as:" under the name). In a match you come
  back as that character at your next respawn ("Next respawn:"); only the character you chose
  in the warm-up, or before joining a match in progress, takes over at once as the match starts.
  If you're dead, you come back as that character when you respawn. Every player has 125 health,
  whatever the character, so a Thug is as tough as a Muro. Your player stands still while the menu is open. The list can be changed
  with `characters` in `[multiplayer]`.
- **Variations**: most characters have other versions of themselves (Konoko's outfits, the
  Strikers' colors, the thug gangs). Press Q/E (or Page Up/Down), click the `<` `>` on the picked
  portrait, or turn the mouse wheel over the big picture to see them (the big picture says
  `3 / 9`), then choose as usual.
- **Your name**: the F2 menu shows it in a text field under its title. Press Tab or click it, type a new one
  (up to 23 letters), and press Enter to keep it (Esc puts the old one back). It's saved, so
  you keep it next time. The score shows everyone's name, and when you look straight at
  another player, their name appears over their head.
- **Map scripts control the character menu and taunts**: a level's BSL scripts (in `main()`, or any function)
  can set four variables. They start over at every level load, before `main()` runs.

  ```
  ark_characterscreen_enabled = true
  ark_characterscreen_instant_swap = true
  ark_characterscreen_flags = 5
  ```

  | Variable | Type | At level load | What it does |
  |---|---|---|---|
  | `ark_characterscreen_enabled` | bool | true on a multiplayer map, false otherwise | F2 works on this map. A single-player map turns it on (a choice changes you at once, there are no respawns); a multiplayer map can turn it off. Off, the player is the map's character |
  | `ark_characterscreen_instant_swap` | bool | false | In a network match, a new choice changes a living player at once instead of at the next respawn |
  | `ark_characters_alwaystaunt` | bool | true on a multiplayer map, false otherwise | Taunts as in multiplayer: the player can taunt any time (not only after a kill), and a new taunt line cuts off the one being said |
  | `ark_characterscreen_flags` | int | -1 (every character) | Which characters F2 offers: add up their numbers below. 0 offers none. Only in a game alone: in a network game the host's Mutators decide |

  The numbers follow the order F2 shows when every character is installed (a missing one doesn't
  change the others'): Konoko 1, Griffin 2, Muro 4, Barabas 8, Shinatama 16, Hasegawa 32, Ninja 64,
  Striker 128, Tanker 256, Comguy 512, Elite 1024, Red 2048, TCTF SWAT 4096, TCTF Trooper 8192,
  Cop 16384, Female Cop 32768, Thug 65536, Mad Bomber 131072, Ninjabot 262144, Sniper 524288,
  Security Guard 1048576, Scientist 2097152, Female Scientist 4194304, Civilian 8388608,
  Female Civilian 16777216, Mutant Muro 33554432, Hanako 67108864, Naomi 134217728,
  Janice 268435456, BGI Sarai 536870912, Kit Ballard 1073741824, Lara the sign bit (make the sum
  negative: subtract 2147483648). Shinatama Evolved, RAYMAN, Dragon Unit and other mods'
  characters have no number: only -1 offers them. So `5` is Konoko and Muro.
- **Map scripts get more control over dialogue**: the game plays one line of dialogue at a
  time, and its `sound_dialog_play_interrupt` leaves the old line's subtitle on screen for that
  line's whole time, so both show at once. Arklite adds three commands:

  ```
  ark_sound_dialog_play_interrupt c01_01_04griffin
  ark_sound_dialog_play_interrupt(c01_01_04griffin, true)
  ark_sound_dialog_stop_all
  ark_sound_dialog_stop_all(true)
  ark_sound_dialog_play_overlap c01_01_02shinatama
  ```

  | Command | What it does |
  |---|---|
  | `ark_sound_dialog_play_interrupt name [immediate]` | As `sound_dialog_play_interrupt`, and the subtitles of the lines it cuts off go too |
  | `ark_sound_dialog_stop_all [immediate]` | Stops every line playing and hides their subtitles; a `sound_dialog_play_block` waiting goes on at once |
  | `ark_sound_dialog_play_overlap name` | Starts a line while another plays: both are heard and both subtitles show (`sound_dialog_play` would skip it). `sound_dialog_play_block` waits until both are done, and any interrupt or `stop_all` stops both. With nothing playing it's `sound_dialog_play` |

  Subtitles fade out in about a second; with `true` (immediate) they're gone at once. A subtitle
  still showing in the second after its line ended counts too. Other text on screen (`message`
  lines, other subtitles) stays. Without Arklite the game doesn't know these commands, and the
  script stops there with an error.
- **Phase cloak**: a player who picks up invisibility sees themselves faintly (30% opaque,
  without the shimmer): only the body's near side, in its own colors, and players or items behind
  it show through. Their shadow fades out completely, as in Oni. Only the cloaked player sees this,
  on their own screen, and only in network games (`use_new_cloak_shader=1` in `[singleplayer]`: in
  single player and local Custom Game too; otherwise the cloak looks as in Oni there). With `cloak_preset=1`
  in `[multiplayer]` they see a stylized look instead: barely there (5%), a fast ripple (a 2-second
  loop) making it waver as if seen under water, what's behind it seen through it slightly zoomed in
  (only inside the body), its shading in soft tones, a faint white outline and color fringes at
  its edges. That look needs a graphics driver with OpenGL 2.0 shaders and framebuffer objects;
  without them the body is simply 5% see-through. Everyone else sees them fade out as in Oni (about 2 seconds, body and shadow, without the shimmer), then nothing of them: no body, shadow or name, not even
  when they're hit. Only when they land a blow does their shimmer flash up for a moment and fade.
  Spectators (/spectate) see every cloaked player as Oni shows them, the fading body and the
  shimmer, with their name. When the cloak wears off the character is back to normal: in stock
  Oni it never fully ended, so motion blur (the ninja's dash afterimages) never came back.
  A force field's shell and the Daodan glow don't give a cloaked player away either: the shell
  isn't drawn for others and the glow stops until the cloak wears off.
- **Force fields** (and the Daodan shield's look), in any game: only the shell's front surface is
  drawn, once, where Oni drew every part's shell front and back, all glowing through each other.
  Needs the same OpenGL 2.0 shaders and framebuffer objects as the cloak's look (without them,
  the shell is drawn as in Oni).
- **Free for all**: players can hit, shoot and throw each other, though they're all on Konoko's
  team. AI characters keep their usual teams.
- **Damage is x1.25**: every hit on a character does a quarter more (rounded).
- **Unlimited taunts**: taunt whenever you like, not only right after a kill. Every player
  hears the same taunt line, and a new taunt cuts off your last one instead of waiting for it.
- **Aiming down while crouched**: every character aims a rifle as low as Konoko does (the gun
  used to stop halfway while the body kept bending). Ninjabot raises and aims the weapons it
  picks up.
- **Overhealing drains a quarter faster**: health above the maximum (from a hypo) goes down
  1 point every 8.8 ticks instead of every 11.

### Spawn points

Every character with the IsPlayer flag is a spawn point. The first one is Konoko, the next ones
are players 2, 3 and 4 when a network match has that many players (on one PC: Konoko and
player 2); the rest aren't spawned, they only mark more spawn points. A map takes as many
players as it has spawn points (at most 4), so a 4-player map needs at least four. Each player starts at a random spawn point and respawns at one that no other living
player is near (the farthest one if every point has someone close). The pick is the same on
every PC and in every replay. A spawn point gives the position and the facing; the class, team
and weapon come from the player's own placement, and every player starts with 125 health.

The `[players]` settings are in [Settings](#settings).

## Mods: global scripts

Oni loads every `.bsl` file in `GameDataFolder/IGMD/global/` before each level's own scripts, so a
mod's script runs on every level, single player and network games alike. An AE package installs
one there with `HasBsl -> Addon` in its `Mod_Info.cfg` and its file in `bsl/common/global/`
(Addon only adds files, so several mods share the folder). Its models and textures go in level0 as
usual (`oni/common/level0_Final/`).

- **Start**: a global script must not have a `main` (the level has one). After the level's `main()`,
  Arklite runs `<file name>_main` of each global script that has one, in file-name order:
  `soda_cans.bsl` runs `soda_cans_main`.
- **Characters** are passed as numbers (their place in the game's list), as `chr_location` and
  `chr_health` take them; Arklite's `ark_chr_*` commands take the same numbers.

| Command | What it does |
|---|---|
| `ark_item_add name model on_pickup` | Adds an item picked up like a power-up, drawn with `model` (an M3GM, without its prefix). Picking it up runs `on_pickup(character)` at once. Up to 16 a level; the same name again changes it |
| `ark_item_added name` | `true` for an item `ark_item_add` added |
| `ark_item_drop name x y z` | An item pops out at that point and falls to the floor: an added one, or `ammo`, `cell`, `hypo`, `shield`, `invis`, `lsi` |
| `ark_on_pickup function` | After any character picks up any item, runs `function(character, item, x, y, z)`: the item's name (a weapon's class, such as `w1_tap`) and where it was |
| `ark_on_kick furniture function` | When a forward kick (forward + kick, also its variants from a step or a crouch) lands on furniture of that class (its `Class` in Catwalk), runs `function(character, furniture, x, y, z)`: the furniture's number and a point just in front of it, at the height of the blow, toward the kicker |
| `ark_on_hit furniture function` | The same for any punch or kick, in any direction, by any character. A blow lands when a striking fist or foot reaches the furniture during the attack's damage frames; each attack lands once |
| `ark_furniture_shake furniture distance seconds` | Shakes furniture (a number an `ark_on_hit` or `ark_on_kick` function was given) back and forth along the last blow, `distance` units at first (up to 4), fading out over the seconds (up to 10). Only its drawing moves: collisions and every other PC's game stay the same, and the parts it shares with the level (where it touches the floor) stay put |
| `ark_random range` | A number from 0 to range - 1, the same on every PC of a network game |
| `ark_mutator_add id "Name" "About"` | Declares a mutator. Arklite reads these lines from the global scripts' text when Oni starts, for the Host page's Mutators list (write the three strings out in full); the command itself does nothing more |
| `ark_mutator_on id` | `true` when the network game's host turned that mutator on (never in a game alone) |
| `ark_chr_heal character amount` | Heals that many hit points, overhealing up to what a hypo allows |
| `ark_chr_give character item amount` | Gives a power-up: `shield` in points (100 is a full force field), `invis` in ticks (60 a second), `ammo`, `cell`, `hypo`, `lsi` |
| `ark_chr_speed character part percent seconds` | Makes a character's `move`, `attack`, `reload`, `holster` (holstering and drawing), `getup` (rising from the floor after a knockdown or a slide) or `pickup` faster by that percent (0-100) for that long; `getup` and `pickup` fall back to `move` or `attack` when not given. `slide` makes a slide cover that percent more ground in the same time (faster and further; its frames aren't sped up). `jump` makes a jump started meanwhile that percent higher and further under the same gravity: the launch and the held-jump lift are scaled so a tapped and a held jump each peak that much higher, and the forward speed so the jump lands that much further on flat ground. Firing isn't affected. A move or attack goes faster by running some of its frames twice in a tick, only on the ground, never a frame where a hit lands or the animation ends, and not during throws, jumps or blends between animations; the reload and draw animations stay on the body through those frames. `reload` also shortens the gun's wait after the reload before it fires again |

In a network game every PC runs the same scripts at the same tick, so:

- **A joiner plays with the host's global scripts.** When its `GameDataFolder\IGMD\global` differs
  from the host's, it downloads the host's into `AE\cache\scripts-<hash>\` (kept for next time) and
  runs those while it plays there; its own folder is never touched, and hosting or playing alone
  uses it again. The host's level0, with the mod's models and textures, comes first, the same way.
- The functions Arklite calls run in the game's tick, after the characters move; `ark_random` gives
  every PC the same numbers. Don't use anything that differs between PCs (the console, the time).
- The host's mutators reach every PC with the lobby; a mod's mutator is saved in the host's
  `Arklite.ini` `[host]` as `mod_<id>=1`. Up to 16 mods' mutators.

Plain BSL has traps (see Catwalk's guide on `.bslx`): `return` inside an `if` ends the function
even when the condition is false, and an expression with a command call and other operators can
go wrong. Put one comparison into a bool variable, then call: `lucky = roll eq 0;` then
`if (lucky) drop_soda_can(chr, 0, x, y, z);`.

For example, a Soda Cans mod (an AE package of its own, not part of Arklite) uses every command
above:

- `ark_item_add` adds four cans; drinking one runs `ark_chr_heal` (orange, 15 health),
  `ark_chr_give` (indigo, 8 force field points; white, 3 seconds of invisibility) or `ark_chr_speed`
  (yellow, 6 seconds of +25% moves, attacks, reloads, getting up, slides and jumps and +50%
  holstering and pickups).
- `ark_on_kick vending_machine` drops a can with `ark_item_drop` in front of the machine, and
  `ark_on_hit vending_machine` shakes it with `ark_furniture_shake`.
- `ark_mutator_add` declares the Soda Surprise mutator; when `ark_mutator_on` says it's on,
  `ark_on_pickup` and `ark_random` give each item picked up a 20% chance of leaving a random can
  (`ark_item_added` skips the cans themselves).

## Record and replay

Multiplayer sends only inputs between PCs, so the same inputs must give the same game on
every PC. This tests that on one machine:

```sh
cd "/path/to/Oni/AE"                      # under Wine; set WINEPREFIX if it isn't ~/.wine
ARKLITE_RECORD=test.akr wine Oni.exe     # play a level for a while, then quit
ARKLITE_REPLAY=test.akr wine Oni.exe     # start the same level the same way, hands off
```

On Windows, see [Settings](#settings). The file goes in `AE/`. Only the first level played is
recorded; recording ends when you leave or restart it. The replay starts when a level loads, feeds the recorded input in place of yours
(leave the controls alone while it runs), and gives control back when the recording runs out.
A recording of another level isn't replayed, and one made by an Arklite with another recording
format version is refused (record it again). the newest `AE/logs/Arklite_<date>_<time>.log` then says `MATCHED` or `DESYNCED`;
for a desync it gives the first tick that differs and, for the first 3 ticks that differ, the
fields that differ (up to 16 per character) with their exact bits.

Recordings are large (roughly 10–80 MB a minute with a few characters fighting).

## Match recordings

Every PC records every network game it plays (warm-up or match, 30 s or more) to
`AE/logs/<log>.<game ID>.akn` when it ends: every player's final input of every tick, the state hash of every
60th tick, the game's settings, and this PC's frames (ticks run, rollbacks, frames that waited for inputs).
A few KB a minute. The recordings of every PC of one game hold the same inputs. One plays again on any PC
with the same game files:

```sh
cd "/path/to/Oni/AE"
ARKLITE_AUTOSTART=<the map> ARKLITE_PLAYBACK=<file>.akn wine Oni.exe   # as fast as it can, then the game stands
# ARKLITE_PLAYBACK_REALTIME=1: at the game's speed;  =<tick>: fast up to that tick, at the game's speed from there
# ARKLITE_PLAYBACK_QUIT=1: Oni closes at the end
```

It runs the game the way a player joining a game in progress catches up, with no network at all, and the log
ends with `playback: played to the end ... N hashes compared, 0 differed; camera at X Y Z, looking ...`, or
`came apart at tick T` with the characters that differ, then how long the ticks took (`playback: N ticks in M
ms`, with `playback: tick T at M ms` every 2000 ticks before it, to compare two builds or two builds of a map over
the same ticks). A map rebuilt with even a slightly different geometry plays differently, so a recording made on
one build of a map comes apart on another (Condemned before and after Catwalk's coordinate snap, 2026-11-19).
The recording names the level0 its PC ran (a host's, when it had switched to one). When that isn't this PC's own
but its pair is in `AE/cache/<dat>-<raw>/` (joining that host put it there), the level loads with it, as for
joining; the log says `playback: the recording's level0 is in cache\...`. Otherwise it plays on this PC's own
level0 and says so. The loading popup covers the fast part; the game shows
from the realtime tick on and stands at the end, where F12 saves it. Every F12 screenshot's log line says where
the camera was, where it looked and the field of view, as does a `/bug` note, so a view can be compared with the
map's geometry. `tools/akn.py FILE` shows a recording; `tools/akn.py A B` compares two PCs' recordings
of one game.

## Network test

Two to four PCs (or Oni windows on one PC) play the same multiplayer map. The host plays Konoko, the joiners play
players 2, 3 and 4 (the next IsPlayer characters) in the order they joined, and only inputs travel
between them. Each joiner talks only to the host, which passes every player's input on to the
others, so only the host needs an open port. A game takes up to the host's **Max players**, and no
more than the map has spawn points; anyone past that hears the server is full.
Inputs travel as changes: each tick's input record carries only the words that differ from the tick
before it in the same packet, each PC sends one input packet a frame with its own input made before any
rollback, and a packet's header carries only what its receiver reads. A 4-player host uploads about 43 KB/s
and each joiner about 7 KB/s (it was 333 and 29 KB/s).
**A slow player pays for their own ping.** The game runs up to 10 ticks past the inputs it has; an input later than
that used to make every PC wait. Now nobody waits for a late input: when one is so late that the other players would
have to wait for it, the host decides it ("same as last tick": buttons held, no aiming; after half a second, nothing
pressed) and sends that to everyone, the late player included, whose own game puts itself right (a jump on their
screen, never on the others'). To make that rare, a player whose round trip to the host (with the other players') is
too long for the 10 ticks has their own controls delayed, just enough for their inputs to reach the host in time.
Alone with the host, a player up to about 230 ms has none and one at 500 ms about 270 ms; with another player near
150 ms, 500 ms gets about 430 ms, and two players at 150 ms about 80 ms each. A slow player (past 150 ms) is told in
yellow in their chat ("Your ping (500 ms) is high: your controls lag 433 ms so others don't wait"), and again when it's
over. A spike (the ping past 150 ms and at least twice the player's usual one, back within 3 seconds) delays the
controls at once too, but the delay is gone about a second after the ping is back (a longer high ping comes down over
about 10 seconds); a lone spike says nothing, three in two minutes say "Your connection is unstable: your ping jumps to
500 ms (Wi-Fi?)". **The host's own connection:** when it hiccups, every player waits for it (nothing comes from
the host to run on), while the host itself never waits. The host follows each other PC's round trip the same way:
when all of them jump at once, and they're at two internet addresses or more, it was the host's connection (players
behind one router hiccup together, so they count as one). When the other PCs are all at one address (one PC, or one
house's), that can't be told from their round trips, so the host asks the Master Server: while it's so, it sends it a
12-byte packet 5 times a second (about 1.4 MB an hour), and those coming back late too mean the host's connection. The host is told
"Your connection is unstable: the players wait for you (Wi-Fi?)" (three in two minutes, or one of 3 seconds or more),
and the players hear it was the host's: their jump isn't counted as their own connection's, and three in two minutes
say "The host's connection is unstable: everyone waits for it". Without a Master Server, a game of two can't tell and
says nothing new. A player whose game stopped for a moment runs a little faster until it's back in step (the stop doesn't count as
ping); one more than about 8 seconds behind is out of the game.
Every PC needs the same Arklite, the same AE and the same map, and must start it the same way.
The host checks this when someone joins: if a joiner's Arklite, Daodan, `daodan.ini`
gameplay settings, `level0_Final` files or map folder (`GameDataFolder/CustomLevels/<map>`) aren't
identical to the host's, the joiner stays out of the lobby and both screens say in red what
differs. Copy that file or folder from one PC to the other and join again.
When only `level0_Final` differs (two AE installs whose patches didn't come out the same), the
joiner gets the host's version and switches to it without restarting Oni, the way Unreal
Tournament fetches a server's packages: the level reloads, and its loading box shows the
download (Esc cancels). Only what differs comes over the network. First the host makes a patch
from a `level0` both PCs have, the original files every AE install keeps in `AE/AEInstaller/vanilla`
or a stock AE pair (Zstandard, `src/level0_patch.c`), once, and keeps it in `AE/cache/.patch/`; your
game rebuilds the host's files from your own and checks them (a mod's `level0` of 197 MB took
7.5 MB). Without such a pair in common, your game looks for the host's version's pieces in your own
`level0` and every version already in the cache, and asks the host for the rest (that mod took
35 MB); the whole pair comes only if that fails too. The files are kept in `AE/cache/<dat hash>-<raw hash>/`, so the
next game with that version starts at once. Your own `GameDataFolder` files are never written.
The host's version is only used while you play on that host: when you host or play alone again,
Oni switches back to your own (through a link to your files in the cache, at the next level
load). Oni can switch up to three times per run (each keeps about 172 MB of memory); after that
it stays on the last version until you restart Oni (the log says so). Menus and fonts keep your
own version's look meanwhile.
When only the map folder differs, the joiner downloads the host's version instead: the level
reloads, and its loading box shows `Downloading (files left/files in the map)` and the current
file's progress and speed. Esc cancels. The joiner's old files go to
`GameDataFolder/CustomLevels.backup/<map>`. A joiner who doesn't have the map at all gets it the
same way: the Join list says `You don't have its map (<map>): Play downloads it.`, and Play
downloads it into `GameDataFolder/CustomLevels/<map>` before the level starts. If that download
fails or you press Esc, you're back in the Join list, which says why. This works for maps in
`CustomLevels`, not for the original levels. Arklite counts as the same when it
was built from the same source: a release download and your own build of that release's commit
can play together. The joiner uses the host's
`respawn_delay` and `item_respawn`.

AI characters: in network games every AI on the map is awake from the level's start and stays awake,
whatever each PC's camera sees (stock Oni wakes AIs as they come into view, which differs from PC to
PC). Rollback keeps Oni's physics memory in every snapshot from the start. The log's
`physics check:` lines name a character woken or put to sleep between ticks, or a physics context
that doesn't match its character; each level's counts come at the next level's load.

The easy way is **Custom Game**: one PC picks a map on the **Host** page and clicks **Host**, the other
adds the host's IP on the **Join** page and clicks **Play**. For scripted tests the environment works
too (a mode set this way stays on for the whole session, even when you pick **Play**):

```sh
cd "/path/to/Oni/AE"
ARKLITE_HOST=1 ARKLITE_AUTOSTART=NewLevel-Versus wine Oni.exe -noswitch               # PC 1
ARKLITE_JOIN=192.168.1.10 ARKLITE_AUTOSTART=NewLevel-Versus wine Oni.exe -noswitch    # PC 2
```

On Windows, set the variables in `cmd` (not PowerShell's `set`) and start `Oni.exe` from that
same window, or put `join=<host's IP>` under `[net]` in `AE\Arklite.ini` and start Oni as usual.
The log's `net:` lines say whether networking is on.

Use the host's IP. On one PC, join `127.0.0.1`; `-noswitch` keeps both in windows.

Until a second player comes, you play the map alone (a joiner's first moments too, as player 2).
Then the level reloads on every PC into the **warm-up**: everyone sees each other and fights, in
step, with no limits. Kills are counted, but the match starts from 0. Press **F3** to be ready ("Press F3 to be ready"
turns from red to green; F3 again to be unready). With fewer than 2 players, "The match will begin when more players
join." shows instead: F3 and `/ready` do nothing, and a player who was ready is unready again when the others leave. Everyone sees "*Name* is ready", in the chat and for
a moment in big green letters under the ready line. When more than half of the players are ready, a
7-second countdown starts (it stops if someone unreadies). At 0 the level reloads on every PC and
the match begins. The score (kills; dying on your own costs a point) is in the top left corner: the score limit
on the left (none without one), then first place and, under it, your place ("2. Name" and the score; the runner-up when
you're first), your row highlighted (black to green when you're first, black to red when not) with its text white, the others' orange. Under it the time left (in a
match without a time limit the time played; 0:00 in the warm-up), and under that the kill feed. With one minute left (in a match longer than
that), **"1 minute remain..."** shows in big blue letters for 3 seconds, with Oni's unused low health beep. From 15 seconds left the time left turns into
Forsaken's countdown digits (red bevelled bars) and moves to the middle of the screen, growing until it's half the screen tall at 10
seconds and see-through (35%) as it grows, and fades out over the last 3 (as UT's SuperDomination moves it).

With rollback (`delay=0`, the default), the host doesn't wait for a second player: it starts the
warm-up alone at once. Anyone who joins a warm-up or a match then comes in without a reload. Their
PC loads the level and replays the game so far, muted and as fast as it can ("Joining the match:
catching up (n%)"), checking along the way that it matches the host's. Then they spawn at a spawn
point no one is near. The host keeps the game's inputs for about 97 minutes; after that, and when a
replay comes out different, a new player comes in the old way:

**Spectators** (the Join page's **Spectate**, a joiner's `/spectate`) have 3 places of their own past
the players'. A spectator isn't one of the game's players: no one waits for its input, the host's time
sync leaves it out, and it can't make anyone's game roll back. The host only sends it everyone's
inputs. It joins the game in progress like anyone, as it goes on; when a match starts or ends it
doesn't reload with the players (nobody waits for its PC to load): it goes back to its lobby and
catches up a moment later. `/spectate` and `/join` tell the host before the reload, so it frees the
place at once; with no place of the other kind free you keep your own (a moment of loading, back where
you were). Someone who joins to play and finds no player's place free (the server filled up while they
downloaded its map or level0) gets a spectator's place instead, and `/join` puts them in the queue to
play (first come, first served) until a place is free. Spectators waiting in that queue come first:
someone new who joins to play while they wait gets a spectator's place too. Spectating needs rollback:
a host with input delay turns spectators away. A spectator's link is a light one: the host sends it the players'
inputs every 50 ms and it confirms what it has every 100 ms, instead of every frame, with no visible difference:
each spectator costs the host about 5–9 KB/s of upload instead of 20–30, and the spectator itself uploads under
1 KB/s. Each packet of inputs the host sends shares its room
between the players: when the round trip is longer than a player's share, it carries the inputs not
sent yet and, with the rest of the share, the oldest ones the other PC hasn't confirmed (the oldest
alone kept a player's inputs from crossing faster than one share per round trip, so the games of four
and five players waited more for every player who came).

With input delay, someone joining during the warm-up reloads the level on every PC a moment
later, which starts the warm-up over (F3 stays as it was). If the countdown is running they come in
with the match instead. Someone joining during a match plays alone until it ends.

A match ends at the host's **Time limit** or **Score limit** (the Host dialog; 0 means none of
that limit). A negative score limit is reached going down, so the players race to kill
themselves. If the time runs out with two or more players sharing the lead, **"SUDDEN DEATH!"**
comes up as big as "FIGHT!" and the match goes on (the time left reads "Sudden death") until one
player is ahead: the next kill or suicide that splits the leaders ends it. When it ends, the game stands still and shows who won, with the ranking if there were
more than two players; press **fire** (the left mouse button) to go back. Fire does nothing for the first 8 seconds, so
players still hitting punch see the result first (the line counts them down). When everyone did, or after 30 seconds, the level reloads on every PC
into the warm-up, where F3 starts the next match.

**F1** opens the help screen as usual, with the game still running (single player's is unchanged). In a
multiplayer game two tabs under **Close** pick its section: **Multiplayer** (the one it opens on) and **Codex** (the
game's own pages). Whatever the section, a vote shows in the box at the bottom, with **Yes** and **No** under it,
and **Join** and **Spectate** at the bottom of the right column do what `/join` and `/spectate` do (the one you can't
use now is gray).

**Multiplayer** has four pages:

- **Scoreboard**: the time left (before the match, the time limit) and the score limit on top, then every
  player's name, score and ping to the host (yellow past 150 ms), best score first. The host is marked. A player who left keeps their
  score there, in blue and marked "(left)", with no ping or Mute box; the score in the top left corner ranks only
  the players still in the game. Tick **Mute** next to a player to hide their chat messages (until you untick it or
  close Oni). Under **Spectators** at the bottom, the spectators' names move slowly along one row; a row too long
  for the box has a wide gap after its last name. A spectator in the queue to play has its place after its name:
  "(1)" is the next to play.
- **Call Vote**: the host's multiplayer maps (its `CustomLevels` maps with two or more player spawn points) beside
  the selected map's preview (its folder's `preview.png`, `.jpg`, `.jpeg` or `.bmp`, or the picture its `level.ini`
  names under `[level] preview`, looked for on your PC: "?" when you don't have the map). Double-click a map to
  call a map vote; the map on now is gray. **Restart** and **Resync** call those votes, and **Score limit** and
  **Time limit** each have a **Vote** button. A vote the host refuses says why there.
- **Admin**, the hosting player's, or on a dedicated server the players its console made admins (`admin <player>`);
  gray for everyone else: the server's name, message of the day, Max
  players, time and score limits and the mutators, changed while the game goes on and saved as the Host page saves
  them. **Apply** changes what you edited: the name, message and Max players at once, the limits from the next
  match, the mutators when the game next restarts (in the lobby at once). If they wait, it asks whether to restart
  now. **Restart** sends everyone back to a warm-up. The chat tells everyone of new limits and mutators. An admin of a
  dedicated server sees "Sent to the server." and then the server's answer under the buttons. Made an admin (or no
  longer one) while F1 is open, the page lights up with the server's values (or grays out) at once.
- **Server Info**: what the Join page's Status says of the game you're in (admin, type, uptime, limits, time left,
  hosted or dedicated), with its name, map, players, mutators and mods.

**Codex** has the game's pages. The **Objective** tab says in one sentence how to win the match. The Diary tab is the
**Move List** there: every move of the character you play right now (another character after F2 has its own
list), each row its input on the left and its name on the right, the situation it needs as a short tag
("P (running)", "K (air)"). A move the game doesn't name but a Diary page does (a mod's, like Konoko's New
Combat Moves) gets the page's name. Inputs are in the chat's notation: **P** (red) punch, **K** (blue) kick,
**Crouch** (yellow), **Jump** (green), **Action** (violet) and the directions ↑ ↓ ← → in white; the box under it
says so. Previous / Next (or the wheel) turn its pages.
The host needs UDP port 27777 open. Over the internet the router must forward it to the host:
when you host, Arklite asks the router to do that itself (UPnP, most home routers allow it), and
a line in your chat says how it went. If it
says your provider shares the router's address (carrier-grade NAT: the router's internet address
is 100.64.x.x to 100.127.x.x, or another private one), forwarding can't help, but hole punching
usually does, and the **Arklite helper** does it for you:

- While you host, your game tells the helper (a small public server, `[net] helper`) what it is,
  every 15 seconds, and your chat says "Your game is on the server list". Players find it in
  **Join**, next to the games on their own network. The list holds every version's games, the
  others in gray (Arklite 0.6.0 and older still see only their own version's).
- When a player's game can't reach yours, it asks the helper, which tells your game the player's
  address, and your game knocks toward it: the same as `/punch`, without anyone typing it. A player
  who typed only your IP is also told your real port (behind a shared address it changes every
  time Oni starts).

The helper never carries the game itself: once both games reach each other they talk directly.
If the helper is down, or you set `listed=0` and the player doesn't know your address, punch by
hand:

1. Type `/ip` in your chat to see your internet address. It changes every time Oni starts. Give
   it to the player outside your network.
2. They join it. While your game can't be reached, their Join list and their lobby screen say the
   host may need to `/punch` them; they type `/ip` in their chat and give you their address.
3. You type `/punch` with their address in your chat. Both games knock toward each other, each
   router takes the other's packets for answers, and they're in.

Addresses are never shown on screen unless you ask (`/ip`), so you can stream your games: the
chat, the lobby screen and the Join list say what to do without them, and a game from the
server list doesn't show its host's address. The logs still have them.

Players on your own network join you as always, by your LAN address. If punching doesn't work (some
routers and mobile networks don't allow it), ask your provider for a public IPv4 address, use a UDP
tunnel such as playit.gg, or let a player without that problem host. If the router doesn't answer
UPnP, forward UDP 27777 to your PC by hand (`upnp=0` under `[net]` stops Arklite asking).

**Strict NATs (test builds only, for now).** Some providers' shared addresses give a game a new
internet port for every PC it talks to, so knocking toward the port the helper saw never gets
through. With a test build, the helper tells both games which side is strict, and the other side
tries the ports around that one for 8 seconds (the Join list says "guessing its port"). If both
sides are strict, or guessing fails, the player's game asks the helper for a relay: a port on the
helper that passes that player's packets to the host and back, and nobody else's (the Join list
says "through the relay"). Only that player goes through it; everyone else still talks to the host
directly. A relayed player costs the helper about 30 KB/s each way, so relays are limited per
player, per game and in bytes a day. The host still knows a relayed player by their own IP, so a
kick removes that player alone, not everyone else behind the relay. So far this has been tried only on a
simulated network of strict and open NATs, not yet with players behind such providers.

Your PC only takes packets from players in your game: the host gives every address a key that
only a PC really at that address can read, and ignores packets without it (the log counts them as
"ignored ... from outside the game"). Received inputs are cleaned of impossible values first.
A joiner's camera, sound, HUD, laser sight and crosshair follow that joiner's own player.

The logs (`AE/logs/Arklite_<date>_<time>.log`; `Arklite-join_...` for a joiner started with
`ARKLITE_JOIN`) say whether the games started the same, and once a second the host and each joiner
compare the game state. `DESYNC` means the games came apart: those two PCs show "Out of sync with
another PC" in red, and the host tells every player in the chat ("Name and the server are out of
sync"), once a session for each player. The log lists this PC's characters at
that tick, and each PC writes `AE/logs/Arklite-desync-host_<date>_<time>.bin` or `...-join_...`
(`-join3` for player 3, and so on). `tools/desync_diff.py` compares two of them and prints every
value that differs. Each PC also writes `Arklite-desyncticks-host_...` / `...-join_...` (about
16 MB): the last 256 ticks one by one (every character, both random-number seeds and the inputs
each tick ran with), and `tools/desync_ticks.py` compares the two PCs' files and names the first
tick and the values where the games split (it reads the files of 0.6.0 and older too, whose header
gave 8 players a tick where a tick holds 5). In a two-player match with input delay, each PC also records the whole game to
`AE/Arklite-net-host.akr` or `AE/Arklite-net-join.akr` (a few MB a minute; `record=0` under `[net]`
turns it off), and `tools/akr_diff.py` compares the two recordings tick by tick and names the first
tick, value and random-number calls that differ.

With rollback, some rollbacks are checked during the match (the first 40, then one in 16): their
ticks run a second time and the two runs are compared. A difference goes to
`AE/logs/Arklite-rollbackcheck_<date>_<time>.txt`.

If a joiner leaves, or sends nothing for 10 seconds, its character leaves the game (a dead one
leaves its corpse), the rest play on, and the chat says who left. Their place goes to the next
player who joins. If the host goes, a joiner plays on alone with everyone else standing
still.

Joining shows your IP address to the host, and hosting shows yours to whoever joins. While you
host, the server list shows your address, your game's name and map to anyone looking at Join
(`listed=0` under `[host]` hides it). The helper keeps addresses only in memory, drops a game 45
seconds after it stops hosting, and logs only counts.

## Troubleshooting

- **No Custom Game button**: open the newest `AE/logs/Arklite_<date>_<time>.log`. If it is missing or says
  `Arklite.dll not found` (that message is still `AE/Arklite.log`), run the installer again. Check that you started the `Oni.exe` in
  `Oni/AE/`, not the one in `Oni/`.
- **A feature does nothing**: the newest `AE/logs/Arklite_<date>_<time>.log` says which patches were applied. A patch is skipped
  when the code at its address isn't what Arklite expects (a different `Oni.exe` or Daodan).
- **Player 2 doesn't move**: the newest `AE/logs/Arklite_<date>_<time>.log` says `XInput didn't load` when no XInput DLL was
  found, and `player 2 is #...` once a level has a second player. Check `p2_pad` in `[players]`.
- **Oni crashes**: the end of the newest `AE/logs/Arklite_<date>_<time>.log` has the crash registers and stack. Include
  it, and the version on its first line, when you report the problem. A register that points into one of Oni's small
  blocks gets a line saying when and from where that block was allocated and freed.
- **Weapons without a model**: each level's load logs `weapons: N weapon classes, all with a model (by file: ...)`, or
  names each ONWC whose model is missing and the file it came from (Oni crashes at `0x41f8b3` drawing the glow of
  one lying on the ground). If a class loses its model after the load, the first frame a weapon of it lies on the
  ground logs `weapons: weapon N on the ground at tick T: its ONWC ... has no model now` before the crash.
- **Memory guard**: every free of Oni's small blocks (up to 1016 bytes) is checked first. A block that is already free,
  or whose end was written over, isn't freed: the log gets `heap: ... can't be freed: ...` with the code freeing it and
  the block's last allocation and free (the tick, and whether it was a tick, a rollback's re-run, outside a tick or
  another thread), and a problem report goes out. At each level's end the log counts that level's small blocks
  (`heap: this level's small blocks: ...`). `ARKLITE_HEAP_CHECK=0` turns the guard off.
- **Floats in network games**: each session's start logs `net: floats: x87 results <hash> under control word <cw>, MXCSR
  <m>` and, when the list changed, `net: modules in Oni: ...` (the DLLs loaded from outside the Windows folder, such as
  overlays). Two PCs of one game must show the same floats line, or the same code gives them different results. A tick
  that starts with another x87 control word or MXCSR than the session's start is logged once.
- **Problem reports**: Arklite sends one by itself, once per game for each kind, when a network game goes out of sync
  (the log, `Arklite-desync-*.bin`, `Arklite-desyncticks-*.bin` and `Arklite-rollbackcheck_*.txt`), when a player stops
  answering or the host is lost (the log), when the memory guard stops a bad free (the log), and after a crash (that
  run's log, at the next start; not for runs with `ARKLITE_PLAYBACK` or `ARKLITE_BENCH` set). It goes to the Arklite
  helper (`[net] helper`, TCP on the same port), packed (LZ4): a desync's is about 1 MB. Before anything leaves your PC,
  internet addresses become `[address]`, the server's name `[server name]`, and paths are cut to the game's folder
  (`<Oni>\`) and Arklite.dll's (`<Arklite>\`): any other folder becomes `[path]\`. Players' names and chat stay, so the
  reports of one game can be found by who played it and what they said. Every report also carries the machine and setup
  dump (`AE/logs/<log>.profile.txt`, written at a level's first frame, each network game and every 10 minutes): Windows
  or Wine and their versions, the CPU and memory, every display adapter and its driver, the one OpenGL draws with, the
  display mode, fullscreen or windowed, DPI, the timer resolution, the MD5 of Oni.exe, Daodan, Arklite and level0, AE's
  installed packages and their versions, `daodan.ini`, `Arklite.ini` (addresses masked), `persist.dat`, and every module
  loaded in Oni, with overlays and hooks named (Steam, Discord, RivaTuner, ReShade...). After every network game of 30 s
  or more (warm-up or match) each PC also sends its recording of it (see "Match recordings"), and `/bug` sends a
  report of its own. The dumps hold only game state. The helper
  keeps no address and deletes reports after 30 days. Every PC of one game tags its report with the same game ID, so a
  desync's reports from both sides are read together.
  The log says `report: sent a ... report` each time. `[reports] send=0` turns them off.

## Building from source

You need `clang`, `lld` and `llvm-dlltool` (any recent LLVM; no MinGW or Visual Studio), and
`zip` for the release zip. On Arch/CachyOS: `pacman -S clang lld llvm zip`; on Debian/Ubuntu:
`apt install clang lld llvm zip`.

```sh
./build.sh      # build/Arklite.dll and build/realbink.dll
./package.sh    # dist/Arklite-<version>.zip, the release zip
./install.sh    # from the repository: links build/*.dll into AE/, so a rebuild needs no reinstall
```

The version is in `VERSION`, and Arklite writes it at the top of the newest `AE/logs/Arklite_<date>_<time>.log`.

**Releasing**: put the new version in `VERSION`, commit, then tag and push it
(`git tag v0.1.0 && git push origin v0.1.0`). The GitHub workflow
(`.github/workflows/build.yml`) builds every push and pull request, and for a `v*` tag
that matches `VERSION` it publishes a release with the zip attached.

**Test builds**: `./package.sh test` makes `dist/Arklite-test-<commit>.zip` from a clean commit
(it refuses uncommitted changes). Testers install it beside their release with `install-test.bat`
or `install-test.sh` (see `README-test.md` in the zip). They find Oni's AE folder themselves: the
folder they're in and the ones around it, then (Windows) the Oni that Windows has registered and
`Oni\AE`, `Games\Oni\AE` and `Program Files\Oni\AE` on every drive, or (Linux) the Wine prefixes in
the home folder; with more than one they ask which. A release in that folder isn't required: they keep
AE's Bink and put Arklite's loader in as `install.bat` does. It lives in `AE/arklite-test/`:

- **Its files**: its own `Arklite.ini`, logs, custom-level saves and Oni's `persist.dat`, copied from
  the release's at the first install. The release's files are never read or written by it.
- **The switch**: Arklite's loader runs it while `AE/arklite-test/active` exists. Options > More... > Other
  switches between the builds (from the next start); `uninstall-test` deletes the folder.
- **On screen**: "Arklite test <commit> · <date>" at the bottom of every frame, screenshots and
  recordings included, and in the window title.
- **Online**: it uses the dev helper, `51.20.130.46:27781`, so testers' games only appear to each
  other. Its problem reports are filed by commit there, and it's the only helper with relays for
  strict NATs (see "Strict NATs" under Network test). To find what goes wrong there, it logs each
  introduction and relay (addresses only as tags that can't be turned back into them) and keeps a copy
  of what each relay passed, chat included, for 30 days (`tools/relay_capture.py` reads one).

`ARKLITE_TEST=1 ./build.sh` builds one into `build/test/` without packaging it.

**Your own build online**: two PCs play together when their Arklite has the same game code, whatever
else differs. `build.sh` prints three hashes, and Arklite logs them when a network game starts:

- **source**: every file; it names the build in logs and problem reports.
- **game code**: every file but the client-side ones; this is what joining compares.
- **client side**: the files in `CLIENT_FILES` at the top of `build.sh`: drawing, the HUD, menus, text,
  chat, sound, screenshots, reports and the network's helpers.

A build of a release's commit with changes in client-side files only joins that release's players (and
the other way round). A change anywhere else, headers included, needs the same change on every PC, or
joining stops with "Arklite's game code (not the same release or commit)". A new source file counts as
game code until it's added to `CLIENT_FILES`, and only a file that never runs in a game tick, writes no
game state and isn't called by game code in a tick belongs there: anything else can make the games come
apart.

| File | What |
| --- | --- |
| `build.sh` | Builds `build/Arklite.dll` and `build/realbink.dll` with clang + lld |
| `package.sh` | Builds and makes `dist/Arklite-<version>.zip` (`package.sh test`: a test build's zip) |
| `install.sh` / `uninstall.sh` | Install or remove (Linux/macOS, Wine). From a release they copy; from the repository they link `build/*.dll` |
| `install.bat` / `uninstall.bat` | Install or remove (Windows) |
| `install-test.*` / `uninstall-test.*` | A test build beside the release, and its removal (in test zips) |
| `tools/gen_char_limit.py` | Regenerates `src/char_limit_sites.h` (needs `objdump`; set the `ONI` and `DAODAN` paths at its top) |
| `tools/gen_respawn_fx.py` | Regenerates `src/respawn_fx_data.h`, the respawn effect's edit lists, from a Catwalk project's classes |
| `tools/oni-bench.sh` | Times a level's frames hands off (`ARKLITE_BENCH`). Set your paths at its top first; it needs a nested KWin and two small helper tools that aren't in this repository |

## License

Arklite is under the ISC license; see `LICENSE`. Oni, the Anniversary Edition, Daodan and Bink
belong to their owners and aren't covered by it.

`Arklite.dll` includes Zstandard 1.5.7 (`src/zstd/`, for level0 patches), Copyright (c) Meta
Platforms, Inc. and affiliates, under its BSD license: see `LICENSE-zstd.txt` in the zip
(`src/zstd/LICENSE.txt` here).

Its background picture scaling (`src/hud_smooth.c`) is a port of the EASU pass of AMD FidelityFX
Super Resolution 1, Copyright (c) 2021 Advanced Micro Devices, Inc., under the MIT license: see
`LICENSE-fsr1.txt` in the zip (`src/LICENSE-fsr1.txt` here).
