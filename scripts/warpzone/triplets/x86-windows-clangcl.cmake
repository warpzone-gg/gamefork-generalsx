# Windows x86 (as upstream's release), cross-compiled on Linux with clang-cl and
# the MSVC CRT/SDK from .toolchain/msvc. Static libraries and static CRT, so the
# game is one exe without vcpkg DLLs.
set(VCPKG_TARGET_ARCHITECTURE x86)
set(VCPKG_CRT_LINKAGE static)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/../clang-cl-x86.cmake")
set(VCPKG_DISABLE_COMPILER_TRACKING ON)
