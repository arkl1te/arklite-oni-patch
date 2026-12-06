#!/bin/bash
# Installs Arklite into Oni Anniversary Edition's AE folder (Linux/macOS, Oni under Wine).
# Undo with uninstall.sh.
#
#   ./install.sh [path/to/Oni/AE]      (or set ONI_AE_DIR; otherwise common Wine prefixes are searched)
#
# From a release zip it copies Arklite.dll and arklite_loader.dll (as realbink.dll) into AE/; the zip
# can be extracted anywhere, AE/ itself included. From the source repository it builds them if needed
# and links them instead, so a rebuild is picked up without reinstalling.
#
#   AE/Arklite.dll                  the mod
#   AE/realbink.dll                 Arklite's loader (Daodan loads this name). The zip carries it as
#                                   arklite_loader.dll, so extracting the zip into AE/ can't overwrite
#                                   AE's own realbink.dll (Bink).
#   AE/bink_orig.dll                AE's original realbink.dll (Bink), renamed; the loader forwards to it
#   AE/GameDataFolder/CustomLevels  where Custom Game looks for levels
#   AE/server.sh, AE/server.bat     start a dedicated server (./server.sh <map folder> [port])
#   AE/Oni-4GB.exe                  Oni.exe with the "large address aware" flag set (Oni.exe itself
#                                   untouched): 4 GB of memory instead of 2, under Wine as on Windows
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
MARKER="Arklite.dll not found"   # a string only Arklite's loader contains
ONI_SHA256=363cf09684ca6b729b62f22f90701d7ebf9a33778e55b191f5040bccdcdd013d
ONI_4GB_SHA256=a092f66576b306659125914a9787d13c71ee358280f49278a19c0a1e51edcadf   # the same with the flag set

die() { echo "error: $*" >&2; exit 1; }
# A file's sha256 (sha256sum on Linux, shasum on macOS); empty when neither is there.
sha() { if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1
        elif command -v shasum >/dev/null; then shasum -a 256 "$1" | cut -d' ' -f1; fi; }
# Arklite's loader: a link (development install) or a file with the marker (3.5 KB; Bink is ~280 KB).
is_loader() { [ -L "$1" ] || { [ -f "$1" ] && grep -aqF "$MARKER" "$1"; }; }

is_ae() { [ -f "$1/Oni.exe" ] && { [ -e "$1/realbink.dll" ] || [ -e "$1/bink_orig.dll" ]; }; }
# Around this file the nearest folder wins: AE under this one, this one (the zip's files extracted
# straight into AE), AE next to it, then up. Oni/ can look like AE (FPS Daodan's readme puts
# realbink.dll next to any Oni.exe), so these are not a search for every match.
find_near() {
	local c
	for c in "$HERE/AE" "$HERE" "$HERE/../AE" "$HERE/.." "$HERE/../.."; do
		is_ae "$c" && { (cd "$c" && pwd -P); return 0; }
	done
	return 0
}
find_ae() {
	local c
	for c in "$HOME"/.wine/drive_c/"Program Files (x86)"/Oni/AE \
	         "$HOME"/.wine/drive_c/"Program Files"/Oni/AE \
	         "$HOME"/Games/*/drive_c/"Program Files (x86)"/Oni/AE \
	         "$HOME"/Games/*/drive_c/"Program Files"/Oni/AE \
	         "$HOME"/.local/share/bottles/bottles/*/drive_c/"Program Files (x86)"/Oni/AE \
	         "$HOME"/Games/Oni/AE "$HOME"/Oni/AE; do
		is_ae "$c" && (cd "$c" && pwd -P)
	done
	return 0
}

AE="${1:-${ONI_AE_DIR:-}}"
[ -n "$AE" ] || AE="$(find_near)"
if [ -z "$AE" ]; then
	mapfile -t found < <(find_ae | sort -u)
	case ${#found[@]} in
	1) AE="${found[0]}" ;;
	0) die "couldn't find Oni's AE folder; run: $0 \"/path/to/Oni/AE\"" ;;
	*) printf 'found more than one AE folder:\n'; printf '  %s\n' "${found[@]}"
	   die "pick one: $0 \"/path/to/Oni/AE\"" ;;
	esac
fi
AE="${AE%/}"

[ -f "$AE/Oni.exe" ]     || die "$AE has no Oni.exe; give the AE folder (Oni/AE), not Oni/"
[ -e "$AE/realbink.dll" ] || [ -e "$AE/bink_orig.dll" ] || die "$AE has no realbink.dll; give the AE folder (Oni/AE), and install Anniversary Edition if it isn't there"
[ -f "$AE/binkw32.dll" ] || die "$AE has no binkw32.dll; install Anniversary Edition (it brings the Daodan DLL)"
ONI_SUM="$(sha "$AE/Oni.exe")"
[ -z "$ONI_SUM" ] || [ "$ONI_SUM" = "$ONI_SHA256" ] || echo "warning: AE/Oni.exe is not the one Arklite was made for; patches that don't match will be skipped (see the newest log in AE/logs/)"

# Release zip or source repository?
if [ -f "$HERE/Arklite.dll" ]; then
	[ -f "$HERE/arklite_loader.dll" ] || die "arklite_loader.dll is not next to install.sh"
	SRC="$HERE"; MODE=copy
else
	[ -f "$HERE/build/Arklite.dll" ] && [ -f "$HERE/build/realbink.dll" ] || "$HERE/build.sh"
	SRC="$HERE/build"; MODE=link
fi

# Keep AE's original realbink.dll (Bink) as bink_orig.dll. When realbink.dll is not Arklite's loader,
# it is the original: a first install, or the AE Installer put it back.
if [ -e "$AE/realbink.dll" ] && ! is_loader "$AE/realbink.dll"; then
	rm -f "$AE/bink_orig.dll"
	mv "$AE/realbink.dll" "$AE/bink_orig.dll"
elif [ ! -e "$AE/bink_orig.dll" ]; then
	# No Bink left: an Arklite zip of 0.4.0 or older, extracted straight into AE/, put its loader over it.
	# AE keeps Bink in its Daodan package, and Oni/binkw32.dll is the same file.
	for b in "$AE"/AEInstaller/packages/*Daodan*/plain/win_only/realbink.dll "$AE/../binkw32.dll"; do
		if [ -f "$b" ] && ! is_loader "$b" && [ "$(wc -c <"$b")" -ge 65536 ]; then
			cp "$b" "$AE/bink_orig.dll"
			echo "AE's realbink.dll (Bink) had been replaced; put it back from $b"
			break
		fi
	done
	[ -e "$AE/bink_orig.dll" ] || die "$AE has no original realbink.dll (Bink) to keep; run the AE Installer again, then this script"
fi

# One copy of the save file from before Arklite (custom levels can write save points to it).
[ -f "$AE/persist.dat" ] && [ ! -e "$AE/persist.dat.before-arklite" ] && cp -p "$AE/persist.dat" "$AE/persist.dat.before-arklite"

if [ $MODE = copy ]; then
	# Extracted straight into AE/: Arklite.dll is already in place.
	if [ ! "$SRC/Arklite.dll" -ef "$AE/Arklite.dll" ]; then
		rm -f "$AE/Arklite.dll"; cp "$SRC/Arklite.dll" "$AE/"
	fi
	rm -f "$AE/realbink.dll"
	cp "$SRC/arklite_loader.dll" "$AE/realbink.dll"
	rm -f "$AE/arklite-test/active"   # a test build beside it (install-test.sh) waits until Options > More... > Other picks it again
	# The dedicated server's scripts, next to Oni.exe where they run (zips of 0.4.1 and older have none).
	for s in server.sh server.bat; do
		if [ -f "$SRC/$s" ] && [ ! "$SRC/$s" -ef "$AE/$s" ]; then
			rm -f "$AE/$s"; cp "$SRC/$s" "$AE/"
		fi
	done
	[ ! -f "$AE/server.sh" ] || chmod +x "$AE/server.sh"
	[ -L "$AE/GameDataFolder/CustomLevels" ] || mkdir -p "$AE/GameDataFolder/CustomLevels"
else
	ln -sfn "$SRC/Arklite.dll"  "$AE/Arklite.dll"
	ln -sfn "$SRC/realbink.dll" "$AE/realbink.dll"
	ln -sfn "$HERE/server.sh"   "$AE/server.sh"
	ln -sfn "$HERE/server.bat"  "$AE/server.bat"
	# Development levels, if this repository sits next to them.
	mkdir -p "$AE/GameDataFolder"
	if [ -d "$HERE/../custom-game/CustomLevels" ] && [ ! -e "$AE/GameDataFolder/CustomLevels" -o -L "$AE/GameDataFolder/CustomLevels" ]; then
		ln -sfn "$(cd "$HERE/../custom-game/CustomLevels" && pwd)" "$AE/GameDataFolder/CustomLevels"
	else
		mkdir -p "$AE/GameDataFolder/CustomLevels"
	fi
fi

# Oni-4GB.exe: Oni.exe isn't "large address aware", so it gets 2 GB of memory, under Wine as on Windows (the
# Linux host of a 2026-12-05 match logged 2048 MB), and an 8-player match could use that up. A copy with that
# one flag (IMAGE_FILE_LARGE_ADDRESS_AWARE, 0x20 in the PE header's characteristics) gets 4 GB. As install.bat:
# made from the player's own Oni.exe, remade at every install, only from the Oni.exe Arklite was made for, and
# checked against the copy install.bat makes. The Join and Host pages switch to it (oni_4gb.c).
rm -f "$AE/Oni-4GB.exe" "$AE/Oni-4GB.exe.part"
FOURGB=
if [ "$ONI_SUM" = "$ONI_SHA256" ]; then
	pe=$(od -An -tu4 -j 60 -N 4 "$AE/Oni.exe" | tr -d ' \n')
	ch=$(od -An -tu1 -j $((pe + 0x16)) -N 1 "$AE/Oni.exe" | tr -d ' \n')
	cp "$AE/Oni.exe" "$AE/Oni-4GB.exe.part"
	printf "\\$(printf %03o $((ch | 0x20)))" | dd of="$AE/Oni-4GB.exe.part" bs=1 seek=$((pe + 0x16)) conv=notrunc 2>/dev/null
	if [ "$(sha "$AE/Oni-4GB.exe.part")" = "$ONI_4GB_SHA256" ]; then
		mv "$AE/Oni-4GB.exe.part" "$AE/Oni-4GB.exe"; FOURGB=1
	else
		rm -f "$AE/Oni-4GB.exe.part"
	fi
fi
echo "Arklite $(cat "$SRC/VERSION" 2>/dev/null || cat "$HERE/VERSION" 2>/dev/null || echo) installed into $AE ($MODE)"
if [ -n "$FOURGB" ]; then
	echo "Start Oni as usual: Join and Host switch it to AE/Oni-4GB.exe (4 GB of memory, Oni.exe 2); starting Oni-4GB.exe skips the switch."
elif [ -z "$ONI_SUM" ]; then
	echo "No AE/Oni-4GB.exe: no sha256sum or shasum to check AE/Oni.exe with. Start Oni as usual (2 GB of memory)."
elif [ "$ONI_SUM" != "$ONI_SHA256" ]; then
	echo "No AE/Oni-4GB.exe: AE/Oni.exe isn't the one Arklite was made for. Start Oni as usual (2 GB of memory)."
else
	echo "No AE/Oni-4GB.exe: the copy came out wrong. Start Oni as usual (2 GB of memory)."
fi
echo "The newest log in AE/logs/ lists what was patched."
