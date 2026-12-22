#!/usr/bin/env bash
# Release build of both games (Zero Hour and the base game Generals) for Linux x86_64 (GeneralsX preset linux64-deploy).
#   scripts/warpzone/build-linux.sh
# Toolchain and caches from env.sh; output in build/linux64-deploy.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
. ./env.sh
# SAGE_UPDATE_CHECK=OFF: the launcher updates the game; upstream's checker
# would point players at GitHub downloads instead.
# GCC 12's libstdc++ includes <debug/debug.h>, which the engine's own debug/
# include directory shadows; include libstdc++'s first so its declarations
# exist (upstream builds with GCC 15, which does not need them).
stddebug="$(echo '#include <debug/debug.h>' | c++ -std=c++20 -x c++ -M - | tr ' \\' '\n\n' | grep '/debug/debug.h$' | head -1)"
cmake --preset linux64-deploy -DCMAKE_CXX_FLAGS="-include $stddebug" -DRTS_BUILD_GENERALS=ON -DRTS_BUILD_ZEROHOUR=ON \
	-DRTS_BUILD_CORE_TOOLS=OFF -DRTS_BUILD_GENERALS_TOOLS=OFF -DRTS_BUILD_ZEROHOUR_TOOLS=OFF \
	-DSAGE_UPDATE_CHECK=OFF -DSDL_X11_XTEST=OFF
cmake --build build/linux64-deploy --target z_generals g_generals -j "${JOBS:-$(nproc)}"
ls -la build/linux64-deploy/GeneralsMD/GeneralsXZH build/linux64-deploy/Generals/GeneralsX
scripts/warpzone/build-dxvk1.sh linux
