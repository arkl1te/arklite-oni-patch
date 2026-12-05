#!/bin/bash
# update-screenshots rig: the latest Arklite release on two hidden Onis, each in its own nested KWin.
#   main: "Arklite", 1920x1080, takes every screenshot     side: "Player 2", 1024x768, hosts the game
# Everything lives in tmp/shots (W). The user's installs (oni-x, oni-game) are only read, never run or written.
#
#   rig.sh setup               download the latest release, build W/pc/{main,side} and W/pfx/{main,side};
#                              MENU_SCALE=200 rig.sh setup: main's Menu UI Scale (default 100), shots in W/out/<it>/
#   rig.sh start               both nested KWins + eitools, systemd-inhibit, the silent sound sink; no Oni yet
#   rig.sh oni PC [K=V ...]    start Oni on PC with extra environment (ARKLITE_HOST=27999 ARKLITE_AUTOSTART=Condemned)
#   rig.sh win PC              the Oni window's client rectangle on its nested screen: X Y W H
#   rig.sh click PC X Y        move (absolute) and left click at client coordinates: the menus, F1, Options over a level
#   rig.sh park PC             move the arrow (absolute) to the client's bottom right corner, out of the picture
#   rig.sh rel PC DX DY        relative motion in 20 px steps: turns the camera in a level; moves the arrow where
#                              `click`/`park` don't reach it (the music player, sometimes the pause menu)
#   rig.sh to PC X Y           home the arrow top left by relative steps, then step to client X Y
#   rig.sh lclick PC           left click where the pointer is
#   rig.sh screen PC FILE      capture the whole nested screen (Spectacle, the rig's config): what holds the keyboard?
#   rig.sh key PC NAME [MS]    tap a key (f1..f12, esc, enter, tab, space, up, down, left, right, a..z, 0..9), held MS ms
#   rig.sh type PC TEXT        type text (a-z A-Z 0-9 space . , ! ? ' -)
#   rig.sh wheel PC N          N notches (positive: down)
#   rig.sh shot PC NAME [alt]  F12 (Alt+F12 with "alt"), wait for the new file, copy it to W/out/<scale>/NAME.png
#   rig.sh quit PC             close that PC's Oni
#   rig.sh stop                close both Onis, both KWins, eitools, the inhibitor
#   rig.sh status              what runs
set -u
W=/home/arkl1te/Projects/oni-decompiled/tmp/shots
SK=$(cd "$(dirname "$0")" && pwd)
REPO=/home/arkl1te/Projects/oni-decompiled/arklite
BASE_AE="${BASE_AE:-/home/arkl1te/Games/oni-game/drive_c/Program Files (x86)/Oni/AE}"   # the release install: no links into the project
BASE_PFX="${BASE_PFX:-/home/arkl1te/Projects/oni-decompiled/tmp/fl1121/pfx}"           # a lab prefix (real user folders), never oni-x
PORT=27999
SINK=arklite_shots_silent
OVR="winemenubuilder.exe=d;mscoree,mshtml="
die() { echo "rig: $*" >&2; exit 1; }
inside() { case "$(readlink -f "$1")" in "$W"/*) return 0 ;; *) return 1 ;; esac; }
res() { [ "$1" = main ] && echo "1920 1080" || echo "1024 768"; }
# Oni can only use a mode Wine lists, and Wine lists no 1920x1080 on a 1920x1200 screen (Oni fell back to 640x480)
screen() { [ "$1" = main ] && echo "2560 1440" || echo "1280 960"; }
pcname() { [ "$1" = main ] && echo "Arklite" || echo "Player 2"; }
pc_ok() { [ "${1:-}" = main ] || [ "${1:-}" = side ] || die "PC is main or side"; }

# Onis of this rig: their environment carries ONI_RIG=shots-<pc>
rig_onis() {
	local p want=${1:-}
	for p in $(pgrep -f 'Oni[-A-Za-z0-9]*\.exe'); do
		tr '\0' '\n' < /proc/$p/cmdline 2>/dev/null | head -1 | grep -qiE '(^|[\\/])Oni[-a-z0-9]*\.exe$' || continue
		if [ -n "$want" ]; then tr '\0' '\n' < /proc/$p/environ 2>/dev/null | grep -qx "ONI_RIG=shots-$want" && echo $p
		else tr '\0' '\n' < /proc/$p/environ 2>/dev/null | grep -qE '^ONI_RIG=shots-(main|side)$' && echo $p; fi
	done
}

cmd_setup() {
	[ -z "$(rig_onis)" ] || die "the rig's Onis are running: rig.sh stop first"
	[ -d "$BASE_AE" ] && [ -f "$BASE_AE/Oni.exe" ] || die "no base AE at $BASE_AE"
	[ -d "$BASE_PFX/drive_c" ] || die "no base prefix at $BASE_PFX"
	mkdir -p "$W"/{release,pc,pfx,out,run}
	# 1. the latest release (GitHub's "Latest"), its game zip and maps zip
	local repo tag ver d
	repo=$(cd "$REPO" && gh repo view --json nameWithOwner -q .nameWithOwner) || die "gh repo view failed"
	tag=$(gh release view -R "$repo" --json tagName -q .tagName) || die "no latest release"
	ver=${tag#v}; d=$W/release/$tag
	mkdir -p "$d"
	gh release view "$tag" -R "$repo" --json assets -q '.assets[] | "\(.name) \(.size)"' > "$d/assets.txt"
	local f
	for f in "Arklite-$ver.zip" "Arklite-maps-$ver.zip"; do
		grep -q "^$f " "$d/assets.txt" || die "release $tag has no $f"
		if [ "$(stat -c %s "$d/$f" 2>/dev/null)" != "$(grep "^$f " "$d/assets.txt" | cut -d' ' -f2)" ]; then
			rm -f "$d/$f"; gh release download "$tag" -R "$repo" -p "$f" -D "$d" || die "download of $f failed"
		fi
		[ "$(stat -c %s "$d/$f")" = "$(grep "^$f " "$d/assets.txt" | cut -d' ' -f2)" ] || die "$f: size differs from the release's"
	done
	rm -rf "$d/x" "$d/maps"; mkdir -p "$d/x" "$d/maps"
	unzip -q "$d/Arklite-$ver.zip" -d "$d/x" && unzip -q "$d/Arklite-maps-$ver.zip" -d "$d/maps" || die "unzip failed"
	local Z; Z=$(dirname "$(find "$d/x" -name install.sh | head -1)")
	[ -f "$Z/Arklite.dll" ] && [ -f "$Z/arklite_loader.dll" ] || die "the zip has no Arklite.dll / arklite_loader.dll"
	echo "$tag" > "$W/release/current"
	case "${MENU_SCALE:-100}" in 100|125|150|175|200|225) echo "${MENU_SCALE:-100}" > "$W/run/menu_scale" ;; *) die "MENU_SCALE: 100 to 225 in steps of 25 (225 is the most 1080 fits)" ;; esac
	# 2. per PC: a reflinked AE copy with the release installed by its own install.sh, the release's maps, fresh settings
	local pc P M
	for pc in main side; do
		P=$W/pc/$pc
		[ -e "$P" ] && { inside "$P" || die "$P leads outside $W"; rm -rf -- "$P"; }
		cp -a --reflink=always "$BASE_AE" "$P" || die "copy of AE failed"
		# drop the base's test build (its 'active' file would run it instead of the release), logs, shots
		rm -rf -- "$P"/arklite-test "$P"/Arklite-test-* "$P"/logs "$P"/screenshots
		# links in the copy point at someone else's files: remove the links only (never their targets)
		while IFS= read -r -d '' f; do rm -f -- "$f"; done < <(find "$P" -type l -print0)
		rm -rf -- "$P/GameDataFolder/CustomLevels"; mkdir -p "$P/GameDataFolder/CustomLevels"
		# the maps zip holds the map folders at its top (0.7.0); a CustomLevels folder inside it, if a later one has one
		M=$(find "$d/maps" -mindepth 1 -maxdepth 3 -type d -name CustomLevels | head -1)
		[ -n "$M" ] || M=$d/maps
		cp -a "$M"/. "$P/GameDataFolder/CustomLevels/" || die "maps copy failed"
		[ -n "$(find "$P/GameDataFolder/CustomLevels" -mindepth 2 -maxdepth 2 -name level.ini)" ] || die "no maps in CustomLevels"
		[ -z "$(find "$P" -type l)" ] || die "links left in $P"
		[ -e "$P/realbink.dll" ] || [ -e "$P/bink_orig.dll" ] || die "$P: no realbink.dll / bink_orig.dll"
		bash "$Z/install.sh" "$P" > "$W/run/install-$pc.txt" 2>&1 || { cat "$W/run/install-$pc.txt"; die "install.sh failed for $pc"; }
		cmp -s "$Z/Arklite.dll" "$P/Arklite.dll" && cmp -s "$Z/arklite_loader.dll" "$P/realbink.dll" || die "$pc: installed files differ from the zip"
		[ ! -e "$P/arklite-test/active" ] || die "$pc: a test build would run"
		rm -rf -- "$P/saves"
		# settings: the release's defaults, plus a name, no internet (no AWS helper, STUN, UPnP, reports), port PORT
		{
			printf '[multiplayer]\r\nname=%s\r\n' "$(pcname $pc)"
			# Menu UI Scale: the release's default (100) unless MENU_SCALE asks for another (main only)
			[ $pc = main ] && [ "${MENU_SCALE:-100}" != 100 ] && printf '[options]\r\nmenu_scale=%s\r\n' "$MENU_SCALE"
			# (main only joins: it binds no port, so it keeps the default 27777 that its Host dialog shows players)
			printf '[net]\r\n'; [ $pc = side ] && printf 'port=%s\r\n' $PORT
			printf 'helper=\r\nstun=\r\nstun2=\r\nupnp=0\r\nrecord=0\r\n'
			printf '[host]\r\nlisted=0\r\n[reports]\r\nsend=0\r\n'
			[ $pc = main ] && printf '[servers]\r\ncount=1\r\n1=127.0.0.1:%s\r\n' $PORT
		} > "$P/Arklite.ini"
		# persist.dat: Oni's resolution (ONtPersistance.resolution, offset 76: u16 width, u16 height, u16 depth)
		python3 -I - "$P/persist.dat" $(res $pc) <<'PY' || die "persist.dat patch failed"
import struct, sys
p, w, h = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
b = bytearray(open(p, 'rb').read())
ow, oh, depth = struct.unpack_from('<HHH', b, 76)
assert depth in (16, 32) and 320 <= ow <= 8192 and 200 <= oh <= 8192, (ow, oh, depth)
struct.pack_into('<HHH', b, 76, w, h, 32)
open(p, 'wb').write(b)
print(f"persist.dat: {ow}x{oh} -> {w}x{h}")
PY
		# its own Wine prefix (a reflinked copy). Sound stays on (without a sound device the level music never
		# starts and the music player's clock reads 99:59); `start` gives it a silent sink of its own
		local X=$W/pfx/$pc
		[ -e "$X" ] && { inside "$X" || die "$X leads outside $W"; rm -rf -- "$X"; }
		cp -a --reflink=always "$BASE_PFX" "$X" || die "prefix copy failed"
		rm -rf -- "$X/drive_c/Program Files (x86)/Oni"
		while IFS= read -r -d '' f; do   # (steamuser -> arkl1te inside the prefix is fine; Desktop -> ~/Desktop is not)
			inside "$f" || die "$f leads outside $W (it would reach the real desktop)"
		done < <(find "$X/drive_c/users" -maxdepth 2 -type l -print0)
		echo "$pc: $(cat "$W/run/install-$pc.txt" | head -1)"
	done
	echo "release $tag ready: $W/pc/{main,side}, Arklite.dll md5 $(md5sum "$Z/Arklite.dll" | cut -c1-8)"
}

kwin_up() {   # $1 pc: a nested KWin with Xwayland, its own config folder, software rendering (no NVIDIA exports)
	local pc=$1 R=$W/run/$1 sw sh before X
	mkdir -p "$R/kwincfg"
	[ -f "$R/kwin.pid" ] && kill -0 "$(cat "$R/kwin.pid")" 2>/dev/null && return 0
	read -r sw sh <<<"$(screen $pc)"
	# Meta moves windows, so KWin never eats Alt+click / Alt+F12. No screen-edge actions: the top left corner
	# opened KWin's Overview when the arrow was homed there, and the Overview took the keyboard (F12 lost); the
	# edge keys alone didn't stop it, so the Overview (and Window View) effects are off
	printf '[MouseBindings]\nCommandAllKey=Meta\n\n[ElectricBorders]\nTop=None\nTopLeft=None\nTopRight=None\nRight=None\nBottomRight=None\nBottom=None\nBottomLeft=None\nLeft=None\n\n[Effect-overview]\nBorderActivate=9\n\n[Plugins]\noverviewEnabled=false\nwindowviewEnabled=false\n\n[TouchEdges]\nBottom=None\nLeft=None\nRight=None\nTop=None\n' > "$R/kwincfg/kwinrc"
	cat > "$R/wrap.sh" <<X
#!/bin/bash
echo "\$DBUS_SESSION_BUS_ADDRESS" > "$R/bus.txt"
export XDG_CONFIG_HOME="$R/kwincfg"
export XDG_CACHE_HOME="$R/kwincache"
exec -a shots-kwin-$pc /usr/bin/kwin_wayland --virtual --xwayland --no-lockscreen --socket shots-$pc --width $sw --height $sh
X
	chmod +x "$R/wrap.sh"; rm -f "$R/bus.txt"
	before=$(ls /tmp/.X11-unix)
	env -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS WAYLAND_DISPLAY= KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 XDG_CONFIG_HOME="$R/kwincfg" \
	  setsid dbus-run-session -- "$R/wrap.sh" > "$R/kwin.log" 2>&1 < /dev/null &
	for _ in $(seq 1 60); do [ -s "$R/bus.txt" ] && break; sleep 0.25; done
	[ -s "$R/bus.txt" ] || { tail -20 "$R/kwin.log"; die "$pc: nested KWin didn't start"; }
	sleep 3
	pgrep -f "^shots-kwin-$pc" | head -1 > "$R/kwin.pid"
	X=$(comm -13 <(echo "$before" | sort) <(ls /tmp/.X11-unix | sort) | head -1)
	[ -n "$X" ] && [ "$X" != X0 ] || die "$pc: no private X display"
	echo ":${X#X}" > "$R/disp.txt"
	# eitool, fed through a FIFO that a sleeper holds open (one libei connection the whole session: Xwayland
	# crashes when Oni locks the pointer and no pointer device exists)
	rm -f "$R/ei.fifo"; mkfifo "$R/ei.fifo"
	(DBUS_SESSION_BUS_ADDRESS=$(cat "$R/bus.txt") setsid "$W/bin/eitool" < "$R/ei.fifo" > "$R/ei.log" 2>&1 & echo $! > "$R/ei.pid") 2> /dev/null
	(setsid sleep infinity > "$R/ei.fifo" 2> /dev/null < /dev/null & echo $! > "$R/hold.pid")   # (no handle on the caller's pipes)
	sleep 1
	kill -0 "$(cat "$R/ei.pid")" 2>/dev/null || { cat "$R/ei.log"; die "$pc: eitool died"; }
	echo "$pc: KWin $(cat "$R/disp.txt") $sw x $sh"
}

cmd_start() {
	[ -x "$W/bin/eitool" ] || gcc -O2 -o "$W/bin/eitool" "$SK/eitool.c" $(pkg-config --cflags --libs libei-1.0 libsystemd) || die "eitool build failed"
	[ -z "$(rig_onis)" ] && ss -uln | grep -q ":$PORT " && die "UDP $PORT is in use (a lab run?): not starting"
	if ! { [ -f "$W/run/inhibit.pid" ] && kill -0 "$(cat "$W/run/inhibit.pid")" 2>/dev/null; }; then
		(setsid systemd-inhibit --what=idle:sleep --who=oni-shots --why="Arklite screenshots" sleep infinity > /dev/null 2>&1 & echo $! > "$W/run/inhibit.pid")
	fi
	# a silent sink for the rig's Onis (unloaded by stop): their sound must never reach the user's speakers
	if ! pactl list short sinks | grep -q "	$SINK	"; then
		pactl load-module module-null-sink sink_name=$SINK sink_properties=device.description=Arklite-screenshots-rig-silent > "$W/run/sink.id" \
			|| die "couldn't make the silent sink"
	fi
	[ -f "$W/run/start.mark" ] && [ -n "$(pgrep -f '^shots-kwin-')" ] || touch "$W/run/start.mark"   # (stop's ~/.config check)
	kwin_up main; kwin_up side
}

# A backstop to PULSE_SINK: for 90 s after an Oni starts (Wine opens its stream once, at Oni's sound start), any
# stream of that PC's Onis on another sink is moved to the silent one; without the silent sink, the Oni is closed
sound_guard() {
	local pc=$1 end=$(( $(date +%s) + 90 )) pids sid
	while [ "$(date +%s)" -lt $end ]; do
		pids=" $(rig_onis $pc | tr '\n' ' ') "
		sid=$(pactl list short sinks | awk -v s=$SINK '$2 == s { print $1 }')
		[ -n "$sid" ] || { echo "no silent sink: closing $pc's Oni"; cmd_quit $pc; return; }
		pactl -f json list sink-inputs 2>/dev/null | python3 -I -c '
import json, sys
pids, sid = set(sys.argv[1].split()), sys.argv[2]
for s in json.load(sys.stdin):
    # (sink 4294967295: a stream still being made, on no sink yet; checked again 0.2 s later)
    if str(s.get("properties", {}).get("application.process.id")) in pids and str(s.get("sink")) not in (sid, "4294967295"):
        print(s["index"], s["sink"])' "$pids" "$sid" | while read -r i from; do
			pactl move-sink-input "$i" $SINK 2>&1 | sed 's/^/  /'
			echo "$(date +%T) stream $i was on sink $from: moved to $SINK (an error above: it had already ended)"
		done
		sleep 0.2
	done
}

cmd_oni() {
	local pc=$1; shift; pc_ok $pc
	local R=$W/run/$pc P=$W/pc/$pc
	[ -s "$R/disp.txt" ] || die "rig.sh start first"
	[ -z "$(rig_onis $pc)" ] || die "$pc's Oni already runs"
	inside "$P/Arklite.dll" && inside "$P/realbink.dll" || die "$pc: game files lead outside $W"
	(cd "$P" && env -u WAYLAND_DISPLAY DISPLAY=$(cat "$R/disp.txt") DBUS_SESSION_BUS_ADDRESS=$(cat "$R/bus.txt") \
	   WINEPREFIX=$W/pfx/$pc WINEDLLOVERRIDES=$OVR ONI_RIG=shots-$pc vblank_mode=0 PULSE_SINK=$SINK "$@" \
	   setsid timeout -k 5 5400 /usr/bin/wine Oni.exe -noswitch > "$R/oni.out" 2>&1 < /dev/null &)
	(sound_guard $pc >> "$R/sound.log" 2>&1 < /dev/null &)
	echo "$pc: Oni starting (log: $P/logs/)"
}

ei() { local pc=$1; shift; local l; for l in "$@"; do echo "$l"; done > "$W/run/$pc/ei.fifo"; }

# Relative motion in steps of at most 20 pixels: one big jump (r 1200 600) didn't move Oni's arrow at all.
# With the music player open (and once in the pause menu over a match) `m` didn't move the arrow, `r` did.
rel_steps() {
	local pc=$1 dx=$2 dy=$3 sx sy lines=()
	while [ "$dx" != 0 ] || [ "$dy" != 0 ]; do
		sx=$dx; [ $sx -gt 20 ] && sx=20; [ $sx -lt -20 ] && sx=-20
		sy=$dy; [ $sy -gt 20 ] && sy=20; [ $sy -lt -20 ] && sy=-20
		lines+=("r $sx $sy" "s 8"); dx=$((dx - sx)); dy=$((dy - sy))
	done
	ei "$pc" "${lines[@]}"
}

cmd_win() {   # the biggest mapped window named like Oni: client X Y W H on the nested screen
	local R=$W/run/$1
	DISPLAY=$(cat "$R/disp.txt") python3 -I "$SK/xwin.py" | awk '$6 ~ /Oni|ONI/ { if ($4*$5 > best) { best=$4*$5; l=$2" "$3" "$4" "$5 } } END { print l }'
}

keycode() {
	case "$1" in
	esc) echo 1 ;; enter) echo 28 ;; tab) echo 15 ;; space) echo 57 ;; backspace) echo 14 ;; lshift|shift) echo 42 ;;
	lalt|alt) echo 56 ;; lctrl|ctrl) echo 29 ;; up) echo 103 ;; down) echo 108 ;; left) echo 105 ;; right) echo 106 ;;
	f1) echo 59 ;; f2) echo 60 ;; f3) echo 61 ;; f4) echo 62 ;; f5) echo 63 ;; f6) echo 64 ;; f7) echo 65 ;; f8) echo 66 ;;
	f9) echo 67 ;; f10) echo 68 ;; f11) echo 87 ;; f12) echo 88 ;;
	1) echo 2 ;; 2) echo 3 ;; 3) echo 4 ;; 4) echo 5 ;; 5) echo 6 ;; 6) echo 7 ;; 7) echo 8 ;; 8) echo 9 ;; 9) echo 10 ;; 0) echo 11 ;;
	minus|-) echo 12 ;; .) echo 52 ;; ,) echo 51 ;; "'") echo 40 ;; /) echo 53 ;;
	q) echo 16 ;; w) echo 17 ;; e) echo 18 ;; r) echo 19 ;; t) echo 20 ;; y) echo 21 ;; u) echo 22 ;; i) echo 23 ;; o) echo 24 ;; p) echo 25 ;;
	a) echo 30 ;; s) echo 31 ;; d) echo 32 ;; f) echo 33 ;; g) echo 34 ;; h) echo 35 ;; j) echo 36 ;; k) echo 37 ;; l) echo 38 ;;
	z) echo 44 ;; x) echo 45 ;; c) echo 46 ;; v) echo 47 ;; b) echo 48 ;; n) echo 49 ;; m) echo 50 ;;
	*) die "unknown key $1" ;;
	esac
}

cmd_type() {
	local pc=$1 t=$2 i c k lines=()
	for ((i = 0; i < ${#t}; i++)); do
		c=${t:i:1}
		case "$c" in
		" ") k=57; lines+=("k $k 1" "s 40" "k $k 0" "s 40") ;;
		[A-Z]) k=$(keycode "${c,,}"); lines+=("k 42 1" "k $k 1" "s 40" "k $k 0" "k 42 0" "s 40") ;;
		"!") lines+=("k 42 1" "k 2 1" "s 40" "k 2 0" "k 42 0" "s 40") ;;
		"?") lines+=("k 42 1" "k 53 1" "s 40" "k 53 0" "k 42 0" "s 40") ;;
		*) k=$(keycode "$c"); lines+=("k $k 1" "s 40" "k $k 0" "s 40") ;;
		esac
	done
	ei "$pc" "${lines[@]}"
}

cmd_shot() {   # $1 pc, $2 name, $3 "alt" for Alt+F12
	local pc=$1 name=$2 R=$W/run/$1 S=$W/pc/$1/screenshots t0 new O=$W/out/$(cat "$W/run/menu_scale" 2>/dev/null || echo 100)
	mkdir -p "$S" "$O"
	t0=$(date +%s.%N); touch -d "@$t0" "$R/shot.mark"; sleep 0.05
	local press=0
	# a second press after 10 s without a file: the first F12 right after Oni starts was lost once
	for press in 1 2; do
		if [ "${3:-}" = alt ]; then ei $pc "k 56 1" "s 80" "k 88 1" "s 120" "k 88 0" "s 80" "k 56 0"
		else ei $pc "k 88 1" "s 120" "k 88 0"; fi
		for _ in $(seq 1 40); do
			new=$(find "$S" -maxdepth 1 -type f -newer "$R/shot.mark" -printf '%T@ %p\n' 2>/dev/null | sort -n | tail -1 | cut -d' ' -f2-)
			[ -n "$new" ] && break 2; sleep 0.25
		done
	done
	[ -n "$new" ] || die "$pc: no new screenshot in $S (F12 didn't reach Oni?)"
	sleep 0.5   # (the file may still be written)
	cp "$new" "$O/$name.png"
	echo "$O/$name.png <- $(basename "$new") $(python3 -I -c "import struct,sys;d=open(sys.argv[1],'rb').read(24);print('%dx%d'%struct.unpack('>II',d[16:24]))" "$O/$name.png")"
}

cmd_quit() {
	local k; k=$(rig_onis "$1")
	[ -n "$k" ] && { kill $k 2>/dev/null; sleep 2; k=$(rig_onis "$1"); [ -n "$k" ] && kill -9 $k 2>/dev/null; }
	WINEPREFIX=$W/pfx/$1 wineserver -k 2>/dev/null   # (its own prefix: no other Oni runs there)
	echo "$1: Oni closed"
}

cmd_stop() {
	local pc R
	for pc in main side; do
		R=$W/run/$pc
		[ -n "$(rig_onis $pc)" ] && cmd_quit $pc
		for f in ei.pid hold.pid kwin.pid; do [ -f "$R/$f" ] && kill "$(cat "$R/$f")" 2>/dev/null; rm -f "$R/$f"; done
		rm -f "$R/disp.txt" "$R/bus.txt"
	done
	[ -f "$W/run/inhibit.pid" ] && { kill "$(cat "$W/run/inhibit.pid")" 2>/dev/null; rm -f "$W/run/inhibit.pid"; }
	[ -s "$W/run/sink.id" ] && { pactl unload-module "$(cat "$W/run/sink.id")" 2>/dev/null; rm -f "$W/run/sink.id"; }
	pactl list short sinks | grep -q "	$SINK	" && echo "the silent sink $SINK is still loaded"
	sleep 1; pgrep -f '^shots-kwin-' && echo "a nested KWin still runs" || echo "rig stopped"
	local leak; leak=$(find "$HOME/.config" -maxdepth 1 -newer "$W/run/start.mark" -printf '%f ' 2>/dev/null)
	echo "~/.config entries changed since start (the rig writes none; check any that is not another app's): ${leak:-none}"
}

cmd_status() {
	local pc
	echo "release: $(cat "$W/release/current" 2>/dev/null || echo none), Menu UI Scale $(cat "$W/run/menu_scale" 2>/dev/null || echo 100)"
	for pc in main side; do echo "$pc: display $(cat "$W/run/$pc/disp.txt" 2>/dev/null || echo -), Oni PIDs: $(rig_onis $pc | tr '\n' ' ')"; done
}

c=${1:-}; shift || true
case "$c" in
setup) cmd_setup ;;
start) cmd_start ;;
oni) cmd_oni "$@" ;;
win) pc_ok "${1:-}"; cmd_win "$1" ;;
click) pc_ok "${1:-}"; read -r ox oy _ _ <<<"$(cmd_win "$1")"; [ -n "$ox" ] || die "no Oni window"
       ei "$1" "m $((ox + $2)) $((oy + $3))" "s 150" "d l" "s 250" "u l" ;;
park) pc_ok "${1:-}"; read -r ox oy cw ch <<<"$(cmd_win "$1")"; [ -n "$ox" ] || die "no Oni window"
      ei "$1" "m $((ox + cw - 40)) $((oy + ch - 40))" ;;
screen) pc_ok "${1:-}"   # the whole nested screen (to see what KWin shows: a dialog, the Overview), with the rig's own config
        env -u DISPLAY DBUS_SESSION_BUS_ADDRESS="$(cat "$W/run/$1/bus.txt")" WAYLAND_DISPLAY=shots-$1 XDG_CONFIG_HOME="$W/run/$1/kwincfg" \
          timeout 20 spectacle -b -n -f -o "$2" > /dev/null 2>&1; ls -la "$2" ;;
rel) pc_ok "${1:-}"; rel_steps "$1" "$2" "$3" ;;
to) pc_ok "${1:-}"; rel_steps "$1" -4000 -4000; sleep 0.3; rel_steps "$1" "$2" "$3" ;;
lclick) pc_ok "${1:-}"; ei "$1" "d l" "s 250" "u l" ;;
key) pc_ok "${1:-}"; k=$(keycode "$2"); ei "$1" "k $k 1" "s ${3:-120}" "k $k 0" ;;
type) pc_ok "${1:-}"; cmd_type "$1" "$2" ;;
wheel) pc_ok "${1:-}"; ei "$1" "w $(( $2 * 120 ))" ;;
shot) pc_ok "${1:-}"; cmd_shot "$@" ;;
quit) pc_ok "${1:-}"; cmd_quit "$1" ;;
stop) cmd_stop ;;
status) cmd_status ;;
*) sed -n "2,23p" "$0"; exit 2 ;;
esac
