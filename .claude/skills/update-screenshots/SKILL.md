---
name: update-screenshots
description: Retake every picture in arklite/screenshots with the latest Arklite release from GitHub, on two hidden Onis (a joiner that takes the shots at 1920x1080 and a host): the folder's own set at 200% Menu UI Scale, original-scale/ at the release's default 100%. Use when asked to update, refresh or retake the screenshots folder, the README's screenshots, or "screenshots of the latest release", e.g. "update the screenshots", "retake the screenshots for v0.8.0".
---

# Update the screenshots folder from the latest release

The pictures in `arklite/screenshots/` show what players get from the **latest GitHub release** (the
one marked Latest), not the working tree: install the release zip and its maps zip into throwaway
copies of AE and take every shot there, with the release's default settings except Menu UI Scale.

Two sets, the same 25 names in each (user's layout, 2026-12-01):
- `arklite/screenshots/*.jpg`: 1920x1080 with **Menu UI Scale 200%** (`MENU_SCALE=200`);
- `arklite/screenshots/original-scale/*.jpg`: 1920x1080 with the release's default 100%.

Everything runs through `rig.sh` next to this file (`rig.sh` alone prints its commands), from the
project root as `arklite/.claude/skills/update-screenshots/rig.sh ...` (written `rig.sh` here). Work
folder `tmp/shots/`: release downloads, `pc/main`, `pc/side`, their Wine prefixes, `out/<scale>/`.

## What the rig keeps safe

- **The user's installs are only read**: AE is copied (reflinks) from `~/Games/oni-game` (the release
  install); the copies' links are removed, never followed; `arklite-test/` is dropped so the release runs.
  Each PC has its own Wine prefix copied from `tmp/fl1121/pfx`, never `oni-x`, so the user's Oni and
  Wine are never touched, even while they play. Never `wineserver -k` outside `tmp/shots/pfx/*`.
- **No internet from the games**: `helper=`, `stun=`, `stun2=`, `upnp=0`, `[host] listed=0`,
  `[reports] send=0`. Nothing reaches the AWS server (check `helper: off` in both logs), so no AWS
  traffic to report. Only `gh release download` goes out.
- **No sound on the speakers**: a null sink `arklite_shots_silent` (`PULSE_SINK`) plus a guard that moves
  any stream of the rig's Onis to it (`tmp/shots/run/<pc>/sound.log`). Don't run without sound: with no
  device the level music never starts and the music player's clock reads 99:59.
- **Nested KWins** (software rendering, no NVIDIA exports) with their own `XDG_CONFIG_HOME`, screen-edge
  actions and the Overview effect off. Anything else run against them (Spectacle: `rig.sh screen`)
  must get that `XDG_CONFIG_HOME` too: once, a bare `spectacle` rewrote the real `~/.config/spectaclerc`.
- `systemd-inhibit` keeps the PC awake while the rig runs; `rig.sh stop` ends all of it.

## Steps (once per set: `MENU_SCALE=200`, then `MENU_SCALE=100`)

1. `MENU_SCALE=200 rig.sh setup`, then `rig.sh start`. Read the setup output: the release tag,
   `installed into ... (copy)` for both PCs, `persist.dat: ... -> 1920x1080`; main's log line `options:`
   says `menu_scale 200`. If a step dies, fix the cause; never weaken a check.
2. `rig.sh oni side ARKLITE_HOST=27999 ARKLITE_AUTOSTART=Condemned` (the host, "Player 2"), then
   `rig.sh oni main` ("Arklite"). Wait for `menu wheel` in main's newest `tmp/shots/pc/main/logs/` log
   and for the side log to reach the warm-up (`a new player's download` lines).
3. Take the scenes below **in this order**. After **every** shot, look at it (e.g.
   `magick tmp/shots/out/200/NAME.png -resize 1280x <scratchpad>/v.jpg`, then Read) and retake it until
   it passes the checks under "Every shot". Never copy a shot you haven't looked at.
4. `rig.sh stop`. It says if the silent sink or a nested KWin is left, and lists the `~/.config` entries
   changed since `start`: other apps (Discord, Code, Plasma's Do Not Disturb timer in plasmanotifyrc)
   write there too; anything KWin/Spectacle-like is the rig's doing: report it.
5. Repeat 1-4 with `MENU_SCALE=100` (shots in `tmp/shots/out/100/`).
6. Make a contact sheet of each set and look at it once more, then convert `out/200/*.png` into
   `arklite/screenshots/` and `out/100/*.png` into `arklite/screenshots/original-scale/` as JPEGs, same
   names with `.jpg`: `cjpegli -q 90 --chroma_subsampling=444 in.png out.jpg` (full color keeps the
   text sharp; about a fifth of the PNG's size). The README links `15-more-options-ingame.jpg`. Check `git status` first: the user may have staged or
   renamed files meanwhile; follow their names and never touch the index (no `git add`/`git rm`/`git mv`).
   Remove a file only when its scene is gone from the list below. Don't edit the README; suggest a line.
7. Report: the release tag, each file (replaced / new / removed) per set, anything that went wrong in
   the release itself (a release bug is a finding for the user, not something to hide behind another shot).

## Moving the arrow

Coordinates are **client pixels at 1920x1080**. The menus are 640 x 480 at 100%, centered; at another
scale S every control moves away from the screen's middle: `x' = 960 + (x - 960) * S/100`,
`y' = 540 + (y - 540) * S/100` (the 200% column below). If a release moves things, take a shot and find
the control on it.

- From the main menu (no level): `rig.sh click main X Y` and `rig.sh park main` (arrow to the bottom
  right corner, out of the picture) work.
- Over a level (F1, the pause menu, Options, the music player) `click`/`park` often don't move the arrow
  (always at 200%). Then: the arrow opens in the middle (960, 540): `rig.sh rel main 920 500` parks it at
  (1880, 1040); from there `rel main (X-1880) (Y-1040)`, wait for the steps (about 5 s for 1400 px),
  `rig.sh lclick main`, and `rel` back to the corner before the shot. The picture shows where it is.
- In the game itself `rel` turns the camera.

## The scenes

File names are the user's. **Menus** (main PC, from the main menu):

| File | 100% | 200% |
|---|---|---|
| `01-main-menu` | park, shot | same |
| `02-options` | click 1080 694 (Options) | click 1200 848 |
| `03-1-more-options` | click 740 724 (More...): the Display tab | click 520 908 |
| `03-2-more-options-audio`, `03-3-...-gameplay`, `03-4-...-input`, `03-5-...-other` | click 744 435 / 483 / 531 / 627 (Controller is gray without a gamepad: skip it) | click 528 330 / 426 / 522 / 714 |
| (back) | click 880 747 (Close), 1080 644 (Custom Game): it opens on Join | 800 954, 1200 748 |
| `04-custom-game` | click 956 638 (Refresh) until the row shows the side's game, "Ready: Play joins it"; click 720 393 (the row): the Contents tab, Map: Condemned | 952 736, 480 246 |
| `16-join-list` | click 1217 377 (Status): admin name, limits, the map's picture, Player 2 | 1474 214 |
| `05-new-level-list` | click 1115 325 (Solo), 826 384 (Condemned, selected) | 1270 110, 692 228 |
| `06-host-dialog` | click 958 325 (Host), 826 384 (Condemned), 824 743 (Host button). Port must read 27777 (main's ini has no port line on purpose) | 956 110, 692 228, 688 946 |
| (join) | click 1142 747 (Cancel), 803 326 (Join), 720 393 (the row), 726 638 (Play); wait for `in the game as player` in main's log | 1324 954, 646 112, 480 246, 492 736 |

**Warm-up on Condemned** (main PC; the spawn is random, any view of it is fine):

| File | Steps (both scales unless said) |
|---|---|
| `07-lobby` | shot: "Press F3 to be ready", "0 of 2 players ready", both names top right |
| `08-character-menu` | key f2 (Arklite's own screen: no menu scale); `rel main -700 -255` puts the arrow on Konoko (highlighted, her preview right); shot; key f2 |
| `09-chat` | key enter, type "hi there", key enter, shot |
| `09-chat-typing` | key enter, type "ready when you are", shot (the line with the caret), key esc |
| `10-scoreboard` | key f1, park (200%: `rel main 920 500`), shot |
| `17-move-list` | Move List (100%: click 730 574; 200%: from the corner `rel main -1380 -432`, lclick, `rel main 1380 432`): "Konoko's moves", colored inputs; shot; key f1 |
| `18-music-player` | wait 2 s after F1 closes (a P too soon is lost), key p; `rel main 920 500` (arrow off the playlist); shot: the clock counts (not 99:59), "Level music (mus_...)", kbps; key p |
| `11-pause-menu-condemned` | key esc, park or `rel main 920 500`, shot: Resume next to the menu |
| `15-more-options-ingame` | Options, More... (100%: click 1080 694, 740 724; 200% from the corner: `rel -680 -192`, lclick, `rel -680 60`, lclick, `rel 1360 132`). More... reopens on the tab used last: it must show Display (200%: from the corner `rel -1352 -806`, lclick, back `rel 1352 806`); shot. Then Close and Resume (200%: `rel -1080 -86`, lclick, `rel -2 -106`, lclick) |

**Match on PowerPlant** (Condemned's rooftops hide the players from each other; PowerPlant's
spawns face each other under the storm sky):

1. Main: key enter, type "/callvote map PowerPlant", key enter. After 4 s the side votes:
   `rig.sh key side enter`, `rig.sh type side "/yes"`, `rig.sh key side enter` (the side's Y key
   didn't count). Wait for main's log to show the new level's `in the game as player` and 8 s more.
2. `rig.sh key main f3`, `rig.sh key side f3`; wait for `the match starts` in main's log and 10 s more.

| File | Steps |
|---|---|
| `12-powerplant` | shot: Player 2 ahead with the name over the head, the clock under the scores. Not in view: `rel main 300 0` and look again |
| `14-hud-100` | shot from the same place (default HUD) |
| `13-skybox` | `rel main 0 -160`, shot (lightning and clouds), `rel main 0 160` |
| `11-pause-menu-powerplant` | key esc, park or `rel main 920 500`, shot |
| `14-hud-225` | Options, More... as above (on Display). The HUD Scaling knob at 100%: about 1022 507 (200%: 1084 474): from the arrow, `rel` onto it, then drag right with the button held (`d l`, `r 4 0` x 18 at 100% / x 36 at 200%, `u l`, written to `tmp/shots/run/main/ei.fifo`), read `hud_scale=` in `tmp/shots/pc/main/Arklite.ini`, nudge (drags of 1-3 px) until 225; Close, Resume, wait 5 s, shot from the 14-hud-100 place |

## Every shot

- 1920x1080 (the `shot` line says so), the release's version in the menus' bottom left corner
  ("Arklite v0.7.0"), never a test build's label; at 200% the Display tab's Menu UI Scale reads 200%.
- No rig leftovers: port 27999 on screen, "Waiting for Player 2...", "No answer" in the Join list, a
  99:59 music clock, an arrow over what the picture shows, a stale picture (the `shot` line names the
  new file).
- The release's defaults (HUD 100%, 4:3 centering) except where the scene changes one.

## When it goes wrong

- **F12 gives nothing**: `shot` presses it twice (the first F12 right after Oni starts was lost once).
  Still nothing: something else has the keyboard. `rig.sh screen main <file>` and look: KWin's
  Overview (Esc closes it), a Wine dialog, the desktop after a click outside the window (click inside).
- **Oni starts at 640x480**: Wine lists no mode for the resolution on that screen size (1920x1080 needs
  the 2560x1440 screen); `startup.txt` lists the modes.
- **A map doesn't load** (`mount: the map needs textures from ...level31_Final.dat, which isn't there`):
  the release's Versus needs a level a stock AE doesn't have (v0.7.0). Report it; use another map.
- **A click lands nowhere in a level**: see "Moving the arrow"; one big `r` jump is ignored, `rel` steps.
- The rig's Onis carry `ONI_RIG=shots-main|side`; `rig.sh quit PC` closes only those.
