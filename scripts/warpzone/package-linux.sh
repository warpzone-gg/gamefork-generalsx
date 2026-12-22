#!/usr/bin/env bash
# Packs the Linux build (build-linux.sh) into dist/<VERSION>/cnc-generals-<VERSION>-linux-x86_64.tar.gz:
#   cnc-generals/cnc-generals        start script (game files, env, crash report)
#   cnc-generals/GeneralsXZH         the Zero Hour engine (stripped; debug info kept in dist/<v>/debug)
#   cnc-generals/GeneralsX           the base game Generals (the same; --game generals)
#   cnc-generals/lib/                SDL3, SDL3_image, GameSpy, DXVK (d3d8 -> d3d9 -> Vulkan)
#   cnc-generals/generalsx.big, fonts/, dxvk.conf, licences
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
version="$(head -1 VERSION)"
b=build/linux64-deploy
dist="dist/$version"
stage="$dist/stage-linux/cnc-generals"
rm -rf "$dist/stage-linux"
mkdir -p "$stage/lib" "$stage/fonts" "$dist/debug"
cp packaging/linux/cnc-generals "$stage/"
chmod +x "$stage/cnc-generals"
for e in GeneralsMD/GeneralsXZH Generals/GeneralsX; do
	n="$(basename "$e")"
	objcopy --only-keep-debug "$b/$e" "$dist/debug/$n.debug"
	strip -o "$stage/$n" "$b/$e"
	chmod +x "$stage/$n"
done
cp -a "$b"/_deps/sdl3-build/libSDL3.so* "$b"/_deps/sdl3_image-build/libSDL3_image.so* "$b"/libgamespy.so "$stage/lib/"
cp -a "$b"/_deps/dxvk-src/lib/libdxvk_d3d8.so* "$b"/_deps/dxvk-src/lib/libdxvk_d3d9.so* "$stage/lib/"
# DXVK 1.x (build-dxvk1.sh): the engine falls back to it when DXVK 2.x finds no Vulkan 1.3 GPU
strip --strip-unneeded -o "$stage/lib/libdxvk1_d3d8.so" build/dxvk1-linux/src/d3d8/libdxvk1_d3d8.so
strip --strip-unneeded -o "$stage/lib/libdxvk1_d3d9.so" build/dxvk1-linux/src/d3d9/libdxvk1_d3d9.so
for f in "$stage"/lib/*.so*; do [ -L "$f" ] || strip --strip-unneeded "$f"; done
cp "$b/generalsx.big" "$stage/"
cp assets/fonts/* "$stage/fonts/"
mkdir -p "$stage/achievements" && cp packaging/warpzone/achievements/*.png "$stage/achievements/"  # icons of the descriptor's [[achievements]]
cp resources/dxvk/dxvk.conf "$stage/"
cp LICENSE.md "$stage/LICENSE-GeneralsX.md"
# libwarpzone is linked statically: its licence and notices go along
wzdir="$(sed -n 's/^WARPZONE_DIR:PATH=//p' "$b/CMakeCache.txt")"
cp "$wzdir/THIRD-PARTY-NOTICES.html" "$stage/THIRD-PARTY-NOTICES-warpzone.html"
cp "$wzdir/LICENSE-MIT" "$stage/LICENSE-warpzone.txt"
cp packaging/README-player.txt "$stage/README.txt"
echo "$version" > "$stage/VERSION"
# nothing of the game may be in a release
if find "$stage" -iname '*.big' ! -name generalsx.big | grep -q .; then echo "game data in the package" >&2; exit 1; fi
for n in GeneralsXZH GeneralsX; do
	LD_LIBRARY_PATH="$stage/lib" ldd "$stage/$n" | grep "not found" && { echo "missing libraries" >&2; exit 1; }
done
out="cnc-generals-$version-linux-x86_64.tar.gz"
tar -C "$dist/stage-linux" -czf "$dist/$out" cnc-generals
(cd "$dist" && { ls cnc-generals-"$version"-*.tar.gz cnc-generals-"$version"-*.zip cnc-generals-"$version"-*.apk 2>/dev/null || true; } | xargs sha256sum > SHA256SUMS)
ls -la "$dist/$out"
