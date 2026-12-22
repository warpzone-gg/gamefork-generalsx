# Source me: every toolchain and cache lives inside the project (never in $HOME).
CCG_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export CCG_ROOT
export VCPKG_ROOT="$CCG_ROOT/.toolchain/vcpkg"
export VCPKG_DOWNLOADS="$CCG_ROOT/.state/vcpkg-downloads"
export VCPKG_DEFAULT_BINARY_CACHE="$CCG_ROOT/.state/vcpkg-bincache"
export VCPKG_BINARY_SOURCES="clear;files,$VCPKG_DEFAULT_BINARY_CACHE,readwrite"
export VCPKG_DISABLE_METRICS=1
export XDG_CACHE_HOME="$CCG_ROOT/.state/cache"
export PIP_CACHE_DIR="$CCG_ROOT/.state/pip"
export FETCHCONTENT_BASE_DIR="$CCG_ROOT/.state/fetchcontent"
export PATH="$CCG_ROOT/.toolchain/bin:$VCPKG_ROOT:$PATH"
mkdir -p "$VCPKG_DOWNLOADS" "$VCPKG_DEFAULT_BINARY_CACHE" "$XDG_CACHE_HOME" "$CCG_ROOT/.toolchain/bin"
export TMPDIR="$CCG_ROOT/.state/tmp"; mkdir -p "$TMPDIR"
# Android build (scripts/warpzone/build-android.sh): NDK r27c, SDK, JDK 17, Gradle in .toolchain/android.
if [ -d "$CCG_ROOT/.toolchain/android/android-ndk-r27c" ]; then
	export ANDROID_NDK_HOME="$CCG_ROOT/.toolchain/android/android-ndk-r27c"
	export ANDROID_HOME="$CCG_ROOT/.toolchain/android/sdk" ANDROID_SDK_ROOT="$CCG_ROOT/.toolchain/android/sdk"
	export JAVA_HOME="$(ls -d "$CCG_ROOT"/.toolchain/android/jdk-17* | head -1)"
	export GRADLE_USER_HOME="$CCG_ROOT/.state/gradle"
	export PATH="$PATH:$CCG_ROOT/.toolchain/android/gradle-8.10.2/bin:$JAVA_HOME/bin"
fi
