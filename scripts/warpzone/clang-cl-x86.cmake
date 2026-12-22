# Cross-compiles the Windows (x86, like upstream's MSVC release) build on Linux:
# clang-cl/lld-link from .toolchain/llvm, the MSVC CRT and Windows SDK unpacked
# by xwin in .toolchain/msvc. Pattern from opents-coop's clang-cl-msvc.cmake.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86)
get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(_tc "${_root}/.toolchain")
set(_msvc_root "${_tc}/msvc")
file(STRINGS "${_msvc_root}/VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt" _ver LIMIT_COUNT 1)
string(STRIP "${_ver}" _ver)
string(REGEX MATCH "^14\\.([0-9]+)\\." _m "${_ver}")
set(_msvc "${_msvc_root}/VC/Tools/MSVC/${_ver}")
set(_sdk "${_msvc_root}/Windows Kits/10")
file(GLOB _sdkv LIST_DIRECTORIES TRUE RELATIVE "${_sdk}/Include" "${_sdk}/Include/*")
list(SORT _sdkv COMPARE NATURAL ORDER DESCENDING)
list(GET _sdkv 0 _sdkv)

set(CMAKE_C_COMPILER "${_tc}/llvm/bin/clang-cl")
set(CMAKE_CXX_COMPILER "${_tc}/llvm/bin/clang-cl")
set(CMAKE_C_COMPILER_TARGET i686-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET i686-pc-windows-msvc)
set(CMAKE_C_FLAGS_INIT "/clang:-fms-compatibility-version=19.${CMAKE_MATCH_1}")
set(CMAKE_CXX_FLAGS_INIT "/clang:-fms-compatibility-version=19.${CMAKE_MATCH_1}")
set(CMAKE_LINKER "${_tc}/llvm/bin/lld-link")
set(CMAKE_AR "${_tc}/llvm/bin/llvm-lib")
set(CMAKE_RC_COMPILER "${_tc}/llvm/bin/llvm-rc" CACHE FILEPATH "" FORCE)
set(CMAKE_MT "${_tc}/llvm/bin/llvm-mt")

set(CMAKE_C_STANDARD_INCLUDE_DIRECTORIES
    "${_msvc}/atlmfc/include" "${_msvc}/include"
    "${_sdk}/Include/${_sdkv}/shared" "${_sdk}/Include/${_sdkv}/ucrt"
    "${_sdk}/Include/${_sdkv}/um" "${_sdk}/Include/${_sdkv}/winrt")
set(CMAKE_CXX_STANDARD_INCLUDE_DIRECTORIES ${CMAKE_C_STANDARD_INCLUDE_DIRECTORIES})
# rc-shim: afxres.h for .rc files without MFC (xwin ships no atlmfc).
set(_rc " /I\"${CMAKE_CURRENT_LIST_DIR}/rc-shim\"")
foreach(_d IN LISTS CMAKE_C_STANDARD_INCLUDE_DIRECTORIES)
    string(APPEND _rc " /I\"${_d}\"")
endforeach()
set(CMAKE_RC_FLAGS_INIT "${_rc}")
string(JOIN " " _lf
    "/libpath:\"${_msvc}/atlmfc/lib/x86\"" "/libpath:\"${_msvc}/lib/x86\""
    "/libpath:\"${_sdk}/Lib/${_sdkv}/ucrt/x86\"" "/libpath:\"${_sdk}/Lib/${_sdkv}/um/x86\"")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_lf}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_lf}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_lf}")
set(CMAKE_DEPFILE_FLAGS_RC "")
set(CMAKE_RC_COMPILE_OBJECT "<CMAKE_RC_COMPILER> /C 65001 <DEFINES> <INCLUDES> <FLAGS> /fo<OBJECT> <SOURCE>")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
# Static CRT everywhere (vcpkg ports included: with a chainloaded toolchain vcpkg
# does not set it), so the exe needs no VC++ redistributable.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
