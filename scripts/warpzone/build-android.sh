#!/usr/bin/env bash
# Android arm64 build of Zero Hour (preset android-arm64, after fadi-labib/Generals-Android):
# libmain.so + DXVK (d3d8/d3d9, meson) + libadrenotools hooks + Mesa Turnip for Adreno.
#   scripts/warpzone/build-android.sh
# Sources (DXVK fork, libadrenotools, Turnip) live in .state/src and .state/dl; output in
# build/android-arm64 and build/android-adrenotools.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
. ./env.sh
: "${ANDROID_NDK_HOME:?Android toolchain missing in .toolchain/android}"
src="$root/.state/src"; mkdir -p "$src" "$root/.state/dl"
[ -d "$src/dxvk-android/.git" ] || git clone -b generalsx-android-v2.6 --recursive https://github.com/fadi-labib/dxvk.git "$src/dxvk-android"
[ -d "$src/libadrenotools/.git" ] || git clone --recursive https://github.com/bylaws/libadrenotools.git "$src/libadrenotools"

# libadrenotools (loads Mesa Turnip on Adreno GPUs, whose stock driver may lack Vulkan 1.3)
if [ ! -f build/android-adrenotools/out/libadrenotools.so ]; then
	cmake -S "$src/libadrenotools" -B build/android-adrenotools -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
		-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON
	cmake --build build/android-adrenotools --parallel
	mkdir -p build/android-adrenotools/out
	find build/android-adrenotools -name '*.so' -not -path '*/out/*' -exec cp -f {} build/android-adrenotools/out/ \;
fi

# Mesa Turnip driver package (K11MCH1/AdrenoToolsDrivers)
turnip_zip="$root/.state/dl/Turnip_v25.3.0_R11.zip"
[ -f "$turnip_zip" ] || curl -fsSL -o "$turnip_zip" https://github.com/K11MCH1/AdrenoToolsDrivers/releases/download/v25.3.0-rc.11/Turnip_v25.3.0_R11.zip

cmake --preset android-arm64 -DSAGE_DXVK_ANDROID_DIR="$src/dxvk-android" -DFETCHCONTENT_BASE_DIR="$root/build/android-arm64/_deps"
cmake --build build/android-arm64 --target z_generals dxvk_d3d8_install -j "${JOBS:-$(nproc)}"
ls -la build/android-arm64/GeneralsMD/Code/Main/libmain.so build/android-arm64/libdxvk_d3d8.so
scripts/warpzone/build-dxvk1.sh android
