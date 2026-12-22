#!/usr/bin/env bash
# Release build of Zero Hour and the base game Generals for Windows x86 (what upstream ships, MSVC ABI with
# real Direct3D 8), cross-compiled here with clang-cl + lld-link and the MSVC
# CRT/Windows SDK in .toolchain/msvc (xwin). vcpkg builds the dependencies with
# the static triplet scripts/warpzone/triplets/x86-windows-clangcl.cmake.
#   scripts/warpzone/build-windows.sh            -> build/win32/GeneralsMD/GeneralsXZH.exe, Generals/GeneralsX.exe
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
. ./env.sh
export PATH="$root/.toolchain/llvm/bin:$PATH"   # midl.exe shim is in .toolchain/bin
cmake -S . -B build/win32 -G Ninja -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
	-DVCPKG_CHAINLOAD_TOOLCHAIN_FILE="$root/scripts/warpzone/clang-cl-x86.cmake" \
	-DVCPKG_TARGET_TRIPLET=x86-windows-clangcl \
	-DVCPKG_OVERLAY_TRIPLETS="$root/scripts/warpzone/triplets" \
	-DVCPKG_OVERLAY_PORTS="$root/cmake/ports" \
	-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded \
	-DRTS_BUILD_GENERALS=ON -DRTS_BUILD_ZEROHOUR=ON \
	-DRTS_BUILD_CORE_TOOLS=OFF -DRTS_BUILD_GENERALS_TOOLS=OFF -DRTS_BUILD_ZEROHOUR_TOOLS=OFF \
	-DSAGE_UPDATE_CHECK=OFF -DRTS_BUILD_OPTION_SAGE_PATCH=OFF -DSAGE_USE_DX8=ON -DRTS_FLAGS=/W3
cmake --build build/win32 --target z_generals g_generals -j "${JOBS:-$(nproc)}"
ls -la build/win32/GeneralsMD/GeneralsXZH.exe build/win32/Generals/GeneralsX.exe
