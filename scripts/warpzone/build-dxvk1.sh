#!/usr/bin/env bash
# DXVK 1.x, the second renderer for GPUs DXVK 2.x cannot run on (Vulkan 1.1-1.2, no BC
# textures: older Mali phones, old Linux GPUs). Base: misyltoad/dxvk-native (DXVK 1.9.2
# native) + our Patches/dxvk1/*.patch (SDL3 WSI, Android, d3d8 frontend from DXVK 2.6,
# software DXT decode, Mali feature fallbacks). Output: libdxvk1_d3d8.so + libdxvk1_d3d9.so
#   scripts/warpzone/build-dxvk1.sh linux     -> build/dxvk1-linux/src/d3d{8,9}/  (after build-linux.sh)
#   scripts/warpzone/build-dxvk1.sh android   -> build/android-arm64/_deps/dxvk1-build-android/src/d3d{8,9}/
#                                                (after build-android.sh configured build/android-arm64)
# DXVK_WARPZONE_MALI=1 at run time hides what a Mali-G72 lacks (test the fallbacks on any GPU).
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
. ./env.sh
target="${1:?linux or android}"
src="$root/.state/src/dxvk1"
base=c8dc91fa
if [ ! -d "$src/.git" ]; then
	git clone https://github.com/misyltoad/dxvk-native.git "$src"
	git -C "$src" checkout -b warpzone "$base"
	git -C "$src" -c user.name=warpzone -c user.email=warpzone@localhost am "$root"/Patches/dxvk1/*.patch
fi
opts=(--buildtype=release -Ddxvk_native_wsi=sdl3 -Denable_d3d10=false -Denable_d3d11=false -Denable_dxgi=false
	-Dnative_so_prefix=libdxvk1_)
case "$target" in
linux)
	b="$root/build/linux64-deploy"; out="$root/build/dxvk1-linux"
	[ -f "$b/_deps/sdl3-build/libSDL3.so" ] || { echo "build-linux.sh first" >&2; exit 1; }
	mkdir -p "$out/lib"
	ln -sfn "$b/_deps/sdl3-build/libSDL3.so" "$out/lib/libSDL3.so"
	ln -sfn "$(ls /usr/lib/x86_64-linux-gnu/libvulkan.so.1)" "$out/lib/libvulkan.so"
	[ -f "$out/build.ninja" ] || meson setup "$out" "$src" "${opts[@]}" -Dnative_libdirs="$out/lib" \
		"-Dcpp_args=-I$b/_deps/sdl3-src/include"
	ninja -C "$out" src/d3d9/libdxvk1_d3d9.so src/d3d8/libdxvk1_d3d8.so
	ls -la "$out"/src/d3d8/libdxvk1_d3d8.so "$out"/src/d3d9/libdxvk1_d3d9.so ;;
android)
	a="$root/build/android-arm64"; out="$a/_deps/dxvk1-build-android"
	[ -f "$a/meson-arm64-android-cross.ini" ] || { echo "build-android.sh first" >&2; exit 1; }
	[ -f "$out/build.ninja" ] || PKG_CONFIG_LIBDIR="$a/sdl3-pkgconfig" meson setup "$out" "$src" \
		--cross-file "$a/meson-arm64-android-cross.ini" -Ddxvk_native_force=true "${opts[@]}" \
		-Dnative_libdirs="$a/_deps/sdl3-build" "-Dcpp_args=-I$a/_deps/sdl3-src/include"
	ninja -C "$out" src/d3d9/libdxvk1_d3d9.so src/d3d8/libdxvk1_d3d8.so
	ls -la "$out"/src/d3d8/libdxvk1_d3d8.so "$out"/src/d3d9/libdxvk1_d3d9.so ;;
*) echo "linux or android" >&2; exit 2 ;;
esac
