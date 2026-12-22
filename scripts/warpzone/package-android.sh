#!/usr/bin/env bash
# Packs the Android build (build-android.sh) into dist/<VERSION>/cnc-generals-<VERSION>-android.apk
# (package gg.warpzone.cncgenerals, arm64-v8a): libmain.so (GeneralsX Zero Hour), SDL3,
# SDL3_image, DXVK d3d8/d3d9, libc++_shared, libadrenotools + hooks, Mesa Turnip (Adreno
# only, picked by DXVK's loader when /dev/kgsl-3d0 exists); assets: fonts, dxvk.conf,
# generalsx.big. No game data: the app imports the player's own files (SetupActivity).
# Signing key: .state/android/release.jks (made once; keep it, updates need the same key).
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
. ./env.sh
version="$(head -1 VERSION)"
b=build/android-arm64
app=android/app
dist="dist/$version"
mkdir -p "$dist" .state/android
key=.state/android/release.jks
if [ ! -f "$key" ]; then
	head -c 24 /dev/urandom | base64 | tr -d '/+=' > .state/android/keypass
	keytool -genkeypair -keystore "$key" -alias cnc-generals -keyalg RSA -keysize 4096 -validity 36500 \
		-storepass "$(cat .state/android/keypass)" -keypass "$(cat .state/android/keypass)" \
		-dname "CN=Warpzone C&C Generals Zero Hour" >/dev/null
fi
lib="$app/jniLibs/arm64-v8a"
rm -rf "$app/jniLibs" "$app/sdl-java" "$app/assets-staged"
mkdir -p "$lib" "$app/sdl-java" "$app/assets-staged/fonts"
strip_to() { "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" --strip-unneeded -o "$2" "$1"; }
mkdir -p "$dist/debug-android"
cp "$b/GeneralsMD/Code/Main/libmain.so" "$dist/debug-android/libmain.so"
strip_to "$b/GeneralsMD/Code/Main/libmain.so" "$lib/libmain.so"
strip_to "$b/_deps/sdl3-build/libSDL3.so" "$lib/libSDL3.so"
strip_to "$b/_deps/sdl3_image-build/libSDL3_image.so" "$lib/libSDL3_image.so"
strip_to "$b/libdxvk_d3d8.so" "$lib/libdxvk_d3d8.so"
strip_to "$b/libdxvk_d3d9.so" "$lib/libdxvk_d3d9.so"
# DXVK 1.x for GPUs without Vulkan 1.3 (Mali-G72 ...; GameActivity picks it), build-dxvk1.sh
strip_to "$b/_deps/dxvk1-build-android/src/d3d8/libdxvk1_d3d8.so" "$lib/libdxvk1_d3d8.so"
strip_to "$b/_deps/dxvk1-build-android/src/d3d9/libdxvk1_d3d9.so" "$lib/libdxvk1_d3d9.so"
[ -f "$b/libgamespy.so" ] && strip_to "$b/libgamespy.so" "$lib/libgamespy.so"
cp "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so" "$lib/"
for f in libadrenotools libhook_impl libmain_hook libfile_redirect_hook libgsl_alloc_hook; do
	cp build/android-adrenotools/out/$f.so "$lib/"
done
# Mesa Turnip ships as a lib*.so so Android extracts it; the start code copies it into
# the private files dir under its own name for adrenotools.
tdir="$(mktemp -d)"; unzip -q -o -j .state/dl/Turnip_v25.3.0_R11.zip -d "$tdir"
cp "$tdir"/vulkan.ad07xx.so "$lib/libvulkan_freedreno.so"; rm -rf "$tdir"
# every NEEDED library must be in the APK or the system
for f in "$lib"/*.so; do
	case "$(basename "$f")" in libvulkan_freedreno.so|lib*hook*.so|libadrenotools.so) continue ;; esac  # loaded by adrenotools in its own namespace
	for n in $(readelf -d "$f" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'); do
		case "$n" in libc.so|libm.so|libdl.so|liblog.so|libandroid.so|libvulkan.so|libEGL.so|libGLESv2.so|libGLESv1_CM.so|libOpenSLES.so|libaaudio.so|libmediandk.so|libz.so|libjnigraphics.so|libnativewindow.so) ;;
		*) [ -f "$lib/$n" ] || { echo "$f needs $n, not in the APK" >&2; exit 1; } ;;
		esac
	done
done
cp -R "$b/_deps/sdl3-src/android-project/app/src/main/java/org" "$app/sdl-java/"
cp assets/fonts/* "$app/assets-staged/fonts/"
cp resources/dxvk/dxvk.conf "$app/assets-staged/"
# DXVK 1.x state cache from a Galaxy A51 (pipelines of a few skirmishes); GameActivity seeds it
cp resources/dxvk/mali-seed.dxvk-cache "$app/assets-staged/"
cp "$b/generalsx.big" "$app/assets-staged/"
# licences: GeneralsX (GPL-3.0 + EA terms), libwarpzone (MIT, linked statically) and its notices
mkdir -p "$app/assets-staged/licenses"
cp LICENSE.md "$app/assets-staged/licenses/LICENSE-GeneralsX.md"
wzdir="$(sed -n 's/^WARPZONE_DIR:PATH=//p' "$b/CMakeCache.txt")"
cp "$wzdir/LICENSE-MIT" "$app/assets-staged/licenses/LICENSE-warpzone.txt"
cp "$wzdir/THIRD-PARTY-NOTICES.html" "$app/assets-staged/licenses/THIRD-PARTY-NOTICES-warpzone.html"
(cd android && gradle -q --console=plain assembleRelease -PGX_VERSION="$version" \
	-PGX_KEYSTORE="$root/$key" -PGX_KEYPASS="$(cat "$root/.state/android/keypass")")
out="cnc-generals-$version-android.apk"
cp "$app/build/outputs/apk/release/app-release.apk" "$dist/$out"
(cd "$dist" && { ls cnc-generals-"$version"-*.tar.gz cnc-generals-"$version"-*.zip cnc-generals-"$version"-*.apk 2>/dev/null || true; } | xargs sha256sum > SHA256SUMS)
ls -la "$dist/$out"
