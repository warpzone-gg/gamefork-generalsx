#!/usr/bin/env bash
# Packs the Windows build (build-windows.sh) into dist/<VERSION>/cnc-generals-<VERSION>-windows-x86.zip:
#   cnc-generals/cnc-generals.exe    start program (packaging/windows/cnc-generals.c)
#   cnc-generals/GeneralsXZH.exe     the Zero Hour engine, GeneralsX.exe the base game Generals (x86, Direct3D 8, static CRT), warpzone.dll
#   cnc-generals/generalsx.big, fonts/, licences
# Miles (mss32.dll) and Bink (binkw32.dll) come from the player's game folder.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
. ./env.sh
version="$(head -1 VERSION)"
b=build/win32
dist="dist/$version"
stage="$dist/stage-windows/cnc-generals"
rm -rf "$dist/stage-windows"
mkdir -p "$stage/fonts"
i686-w64-mingw32-gcc -O2 -Wall -municode -mwindows -static -s -o "$stage/cnc-generals.exe" \
	packaging/windows/cnc-generals.c -lwinhttp -lshell32
cp "$b/GeneralsMD/GeneralsXZH.exe" "$b/Generals/GeneralsX.exe" "$stage/"
# libwarpzone (accounts, cloud saves, warp mode, leaderboards), linked as a DLL from clang-cl
wzdir="$(sed -n 's/^WARPZONE_DIR:PATH=//p' "$b/CMakeCache.txt")"
cp "$wzdir/lib/warpzone.dll" "$stage/"
cp "$wzdir/THIRD-PARTY-NOTICES.html" "$stage/THIRD-PARTY-NOTICES-warpzone.html"
cp "$wzdir/LICENSE-MIT" "$stage/LICENSE-warpzone.txt"
cp "$b/generalsx.big" "$stage/"
cp assets/fonts/* "$stage/fonts/"
mkdir -p "$stage/achievements" && cp packaging/warpzone/achievements/*.png "$stage/achievements/"  # icons of the descriptor's [[achievements]]
cp LICENSE.md "$stage/LICENSE-GeneralsX.md"
sed 's/$/\r/' packaging/README-player.txt > "$stage/README.txt"
echo "$version" > "$stage/VERSION"
if find "$stage" -iname '*.big' ! -name generalsx.big | grep -q .; then echo "game data in the package" >&2; exit 1; fi
out="cnc-generals-$version-windows-x86.zip"
rm -f "$dist/$out"
(cd "$dist/stage-windows" && zip -qr "../$out" cnc-generals)
(cd "$dist" && { ls cnc-generals-"$version"-*.tar.gz cnc-generals-"$version"-*.zip cnc-generals-"$version"-*.apk 2>/dev/null || true; } | xargs sha256sum > SHA256SUMS)
ls -la "$dist/$out"
