#!/usr/bin/env bash
# Sets up, inside the checkout, what scripts/warpzone/build-*.sh expect from env.sh
# (.toolchain/ and .state/), on a Debian 12 container (linux, windows) or an Ubuntu
# runner (android). Usage: .github/ci/toolchain.sh <linux|windows|android>
set -euo pipefail
target="${1:?linux, windows or android}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
WZ_VERSION="${WZ_VERSION:?}"
VCPKG_COMMIT=6fdd23fa0a9479a9f9a1c48178696f60cf39255d
LLVM_VERSION=20.1.8
XWIN_VERSION=0.10.0
mkdir -p .toolchain/bin .state/libwarpzone .state/dl

# cmake 3.31 and meson in a venv (the build scripts find them on PATH)
python3 -m venv .toolchain/pyenv
.toolchain/pyenv/bin/pip install -q "cmake==3.31.6" "meson==1.12.1" ninja
ln -sf ../pyenv/bin/cmake .toolchain/bin/cmake
ln -sf ../pyenv/bin/ctest .toolchain/bin/ctest
ln -sf ../pyenv/bin/meson .toolchain/bin/meson
ln -sf ../pyenv/bin/ninja .toolchain/bin/ninja
echo "$root/.toolchain/bin" >> "$GITHUB_PATH"

# vcpkg at the commit the project builds with (full history: vcpkg.json's builtin-baseline)
if [ ! -x .toolchain/vcpkg/vcpkg ]; then
	git clone -q https://github.com/microsoft/vcpkg.git .toolchain/vcpkg
	git -C .toolchain/vcpkg checkout -q "$VCPKG_COMMIT"
	.toolchain/vcpkg/bootstrap-vcpkg.sh -disableMetrics
fi

# libwarpzone from the platform's release, checked against its SHA256SUMS
wz_get() {
	local name="libwarpzone-$WZ_VERSION-$1" ext="$2"
	local base="https://github.com/warpzone-gg/warpzone/releases/download/v$WZ_VERSION"
	curl -fsSL -o ".state/dl/$name.$ext" "$base/$name.$ext"
	curl -fsSL -o .state/dl/SHA256SUMS-wz "$base/SHA256SUMS"
	(cd .state/dl && grep " $name.$ext\$" SHA256SUMS-wz | sha256sum -c -)
	case "$ext" in
	zip) unzip -q -o ".state/dl/$name.$ext" -d .state/libwarpzone ;;
	*) tar -C .state/libwarpzone -xzf ".state/dl/$name.$ext" ;;
	esac
}

case "$target" in
linux)
	wz_get x86_64-linux-gnu tar.gz ;;
windows)
	wz_get i686-windows-gnu zip
	# clang-cl/lld-link (the same LLVM as the local cross build)
	curl -fsSL "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_VERSION/LLVM-$LLVM_VERSION-Linux-X64.tar.xz" \
		| tar -xJ -C .toolchain
	mv ".toolchain/LLVM-$LLVM_VERSION-Linux-X64" .toolchain/llvm
	# MSVC CRT and Windows SDK (xwin; Microsoft's licence accepted for the build)
	curl -fsSL "https://github.com/Jake-Shadle/xwin/releases/download/$XWIN_VERSION/xwin-$XWIN_VERSION-x86_64-unknown-linux-musl.tar.gz" \
		| tar -xz -C .state/dl
	".state/dl/xwin-$XWIN_VERSION-x86_64-unknown-linux-musl/xwin" --accept-license --arch x86 \
		--crt-version 14.44.17.14 --sdk-version 10.0.26100 --include-atl --cache-dir .state/xwin-cache \
		splat --include-debug-libs --use-winsysroot-style --preserve-ms-arch-notation --output .toolchain/msvc
	rm -rf .state/xwin-cache
	mkdir -p .toolchain/msvc/VC/Auxiliary/Build
	echo 14.44.17.14 > .toolchain/msvc/VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt
	# midl.exe stand-in (scripts/warpzone/midl.exe): widl with mingw-w64's IDL files
	ln -sf "$(command -v i686-w64-mingw32-widl)" .toolchain/bin/i686-w64-mingw32-widl
	ln -sf ../../scripts/warpzone/midl.exe .toolchain/bin/midl.exe
	# Wine's IDL files and stdole2.tlb (libwine-dev), where the shim looks for them
	idl="$(find /usr/include/wine /usr/share/mingw-w64 /usr/i686-w64-mingw32 -name oaidl.idl 2>/dev/null | head -1)"
	tlb="$(find /usr/lib -name stdole2.tlb 2>/dev/null | head -1)"
	[ -n "$idl" ] || { echo "no oaidl.idl" >&2; exit 1; }
	mkdir -p .toolchain/wine/include/wine .toolchain/wine/lib/wine
	ln -sfn "$(dirname "$idl")" .toolchain/wine/include/wine/windows
	[ -n "$tlb" ] && ln -sfn "$(dirname "$tlb")" .toolchain/wine/lib/wine/i386-windows ;;
android)
	wz_get aarch64-linux-android tar.gz
	# NDK r27c, SDK and JDK 17 of the runner, Gradle 8.10.2, where env.sh looks for them
	sdk="${ANDROID_SDK_ROOT:-$ANDROID_HOME}"
	{ yes || :; } | "$sdk/cmdline-tools/latest/bin/sdkmanager" --install "ndk;27.2.12479018" "platforms;android-34" "build-tools;34.0.0" > /dev/null
	mkdir -p .toolchain/android
	ln -sfn "$sdk/ndk/27.2.12479018" .toolchain/android/android-ndk-r27c
	ln -sfn "$sdk" .toolchain/android/sdk
	ln -sfn "${JAVA_HOME_17_X64:?}" .toolchain/android/jdk-17
	curl -fsSL -o .state/dl/gradle.zip https://services.gradle.org/distributions/gradle-8.10.2-bin.zip
	unzip -q -o .state/dl/gradle.zip -d .toolchain/android
	# the Android signing key from the repository's secrets (updates need the same key)
	mkdir -p .state/android
	if [ -n "${ANDROID_KEYSTORE_BASE64:-}" ]; then
		printf '%s' "$ANDROID_KEYSTORE_BASE64" | base64 -d > .state/android/release.jks
		printf '%s' "$ANDROID_KEYSTORE_PASSWORD" > .state/android/keypass
	fi ;;
*) echo "linux, windows or android" >&2; exit 2 ;;
esac
