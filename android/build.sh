#!/usr/bin/env bash
# Builds the Android APK of Milestone 1 (docs/ANDROID_GLES.md §9) on a machine
# with the NDK, a CMake at least 3.25 and a Gradle, and nothing else: no Android
# Studio, no project files to open, and no phone attached. CI runs it
# (.github/workflows/android.yml); the user's side of Milestone 1 is installing
# the artifact and sending the log.
#
#   ANDROID_NDK_HOME=/opt/android-ndk-r27 ./android/build.sh
#
# What happens, in the order that a failing line of output names:
#
#   1. CMake configures the tree for arm64-v8a with the GLES backend only, which
#      is why no shader compiler, no volk, no VMA and no CPython are built at all
#      (docs/ANDROID_GLES.md §1, §6, §8).
#   2. `ninja openbl_probe` builds libopenbl_probe.so.
#   3. SDL's own Java (SDLActivity and friends) is copied out of the SDL source
#      CMake fetched, so the repository holds no vendored third-party source and
#      the Java always matches the pinned tag (cmake/Dependencies.cmake).
#   4. Gradle packs the .so, the Java and the manifest into a debug-signed APK.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/.." && pwd)"
build="${OPENBL_ANDROID_BUILD:-$root/build/android-arm64}"
abi="${OPENBL_ANDROID_ABI:-arm64-v8a}"
api="${OPENBL_ANDROID_API:-26}"

if [[ -z "${ANDROID_NDK_HOME:-}" && -n "${ANDROID_NDK_LATEST_HOME:-}" ]]; then
  export ANDROID_NDK_HOME="$ANDROID_NDK_LATEST_HOME"
fi
if [[ -z "${ANDROID_NDK_HOME:-}" && -d "${ANDROID_HOME:-}/ndk" ]]; then
  ANDROID_NDK_HOME="$(ls -1d "$ANDROID_HOME"/ndk/* | sort -V | tail -1)"; export ANDROID_NDK_HOME
fi
if [[ ! -f "${ANDROID_NDK_HOME:-}/build/cmake/android.toolchain.cmake" ]]; then
  echo "android/build.sh: set ANDROID_NDK_HOME to an NDK (looked in ANDROID_HOME/ndk too)" >&2
  exit 1
fi
echo "== NDK: $ANDROID_NDK_HOME"

cmake -S "$root" -B "$build" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI="$abi" -DANDROID_PLATFORM="android-$api" -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DOPENBL_BUILD_GAME=ON -DOPENBL_BUILD_TESTS=OFF -DOPENBL_BUILD_TOOLS=OFF \
  -DOPENBL_BUILD_PROBE=ON -DOPENBL_RHI_VULKAN=OFF -DOPENBL_RHI_OPENGL=ON \
  -DOPENBL_WITH_FFMPEG=OFF
ninja -C "$build" openbl_probe

so="$(find "$build" -name "libopenbl_probe.so" -print -quit)"
echo "== library: $so"
jni="$root/android/app/src/main/jniLibs/$abi"
mkdir -p "$jni"
cp "$so" "$jni/"
ls -l "$jni"

# SDL's Java side, from the source that was fetched for this build.
sdl_src="$(find "$build/_deps" -maxdepth 1 -type d -name 'sdl*-src' -print -quit)"
java_dir="$sdl_src/android-project/app/src/main/java/org/libsdl"
if [[ ! -d "$java_dir" ]]; then
  echo "android/build.sh: no SDL java under $java_dir" >&2
  exit 1
fi
rm -rf "$root/android/app/src/main/java/org/libsdl"
mkdir -p "$root/android/app/src/main/java/org"
cp -r "$java_dir" "$root/android/app/src/main/java/org/libsdl"
echo "== SDL java: $(ls "$root/android/app/src/main/java/org/libsdl/app" | wc -l) files"

gradle="${GRADLE:-gradle}"
# Tell Gradle which NDK built the library, so it does not pick another one from
# the SDK and complain about the ABIs.
ndk_args=("-POPENBL_NDK_VERSION=${OPENBL_NDK_VERSION:-$(basename "$ANDROID_NDK_HOME")}")
( cd "$root/android" && "$gradle" --no-daemon "${ndk_args[@]}" assembleDebug ) || {
  echo "android/build.sh: gradle assembleDebug failed" >&2; exit 1; }
apk="$root/android/app/build/outputs/apk/debug/app-debug.apk"
ls -l "$apk"
echo "== APK: $apk"
