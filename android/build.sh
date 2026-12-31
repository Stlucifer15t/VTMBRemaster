#!/usr/bin/env bash
# Builds the Android APK of Milestone 1 (docs/ANDROID_GLES.md §9) on a machine
# with the NDK, a CMake at least 3.25 and a Gradle, and nothing else: no Android
# Studio, no project files to open, and no phone attached. CI runs it phase by
# phase (.github/workflows/android.yml), so that a failure names its phase; run it
# without an argument to do all three.
#
#   ANDROID_NDK_HOME=/opt/android-ndk-r27 ./android/build.sh
#
# The phases:
#
#   configure  CMake for arm64-v8a with the GLES backend only, which is why no
#              shader compiler, no volk, no VMA and no CPython are needed at all
#              (docs/ANDROID_GLES.md §1, §6, §8).
#   native     `ninja openbl_probe`, which is libopenbl_probe.so.
#   apk        SDL's own Java copied out of the SDL source CMake fetched (so this
#              repository holds no vendored third-party source and the Java always
#              matches the pinned tag), then Gradle packing the library, the Java
#              and the manifest.
set -euo pipefail

phase="${1:-all}"

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/.." && pwd)"
build="${OPENBL_ANDROID_BUILD:-$root/build/android-arm64}"
game_build="${OPENBL_ANDROID_GAME_BUILD:-$root/build/android-arm64-game}"
abi="${OPENBL_ANDROID_ABI:-arm64-v8a}"

# A local copy of the universal signing key (~/.config/openbl, outside the
# repository): CI passes the same material through GitHub Actions secrets
# (docs/ANDROID_GLES.md §15).
if [[ -z "${OPENBL_KEYSTORE_FILE:-}" && -f "$HOME/.config/openbl/openbl-release.p12" && -f "$HOME/.config/openbl/openbl-signing-password" ]]; then
  export OPENBL_KEYSTORE_FILE="$HOME/.config/openbl/openbl-release.p12"
  export OPENBL_KEYSTORE_PASSWORD="$(cat "$HOME/.config/openbl/openbl-signing-password")"
  export OPENBL_KEY_PASSWORD="${OPENBL_KEY_PASSWORD:-$OPENBL_KEYSTORE_PASSWORD}"
  export OPENBL_KEY_ALIAS="${OPENBL_KEY_ALIAS:-openbl}"
fi
api="${OPENBL_ANDROID_API:-26}"

find_ndk() {
  if [[ -z "${ANDROID_NDK_HOME:-}" && -n "${ANDROID_NDK_LATEST_HOME:-}" ]]; then
    export ANDROID_NDK_HOME="$ANDROID_NDK_LATEST_HOME"
  fi
  if [[ -z "${ANDROID_NDK_HOME:-}" && -d "${ANDROID_HOME:-}/ndk" ]]; then
    # Prefer the release SDL's own android-project asks for, then the newest one
    # that is not the very latest: a build machine usually holds three NDKs and the
    # newest is often a beta whose clang this project has never been compiled by.
    for want in 28 27 26; do
      hit="$(ls -1d "$ANDROID_HOME"/ndk/${want}.* 2>/dev/null | sort -V | tail -1 || true)"
      if [[ -n "$hit" ]]; then ANDROID_NDK_HOME="$hit"; break; fi
    done
    if [[ -z "${ANDROID_NDK_HOME:-}" ]]; then
      ANDROID_NDK_HOME="$(ls -1d "$ANDROID_HOME"/ndk/* | sort -V | tail -1)"
    fi
    export ANDROID_NDK_HOME
  fi
  if [[ ! -f "${ANDROID_NDK_HOME:-}/build/cmake/android.toolchain.cmake" ]]; then
    echo "android/build.sh: set ANDROID_NDK_HOME to an NDK (ANDROID_HOME/ndk was looked in too)" >&2
    return 1
  fi
}

case "$phase" in
  configure)
    find_ndk
    echo "== NDK: $ANDROID_NDK_HOME"
    cmake -S "$root" -B "$build" -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
      -DANDROID_ABI="$abi" -DANDROID_PLATFORM="android-$api" -DANDROID_STL=c++_static \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DOPENBL_BUILD_GAME=ON -DOPENBL_BUILD_TESTS=OFF -DOPENBL_BUILD_TOOLS=OFF \
      -DOPENBL_BUILD_PROBE=ON -DOPENBL_RHI_VULKAN=OFF -DOPENBL_RHI_OPENGL=ON \
      -DOPENBL_WITH_FFMPEG=OFF
    ;;
  native)
    ninja -C "$build" openbl_probe
    ;;
  game-configure)
    find_ndk
    echo "== NDK: $ANDROID_NDK_HOME"
    cmake -S "$root" -B "$game_build" -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
      -DANDROID_ABI="$abi" -DANDROID_PLATFORM="android-$api" -DANDROID_STL=c++_static \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DOPENBL_BUILD_GAME=ON -DOPENBL_BUILD_TESTS=OFF -DOPENBL_BUILD_TOOLS=OFF \
      -DOPENBL_BUILD_PROBE=OFF -DOPENBL_RHI_VULKAN=ON -DOPENBL_RHI_OPENGL=ON \
      -DOPENBL_WITH_FFMPEG=OFF
    ;;
  game-native)
    ninja -C "$game_build" openbl_vtmb
    test -s "$game_build/src/rhi/CMakeFiles/openbl_rhi.dir/vulkan/vulkan_device.cpp.o"
    test -s "$game_build/src/rhi/CMakeFiles/openbl_rhi.dir/opengl/gles_device.cpp.o"
    ;;
  game-apk)
    so="$(find "$game_build" -name "libopenbl_vtmb.so" -print -quit)"
    if [[ -z "$so" ]]; then
      echo "android/build.sh: no libopenbl_vtmb.so under $game_build (run the game-native phase)" >&2
      exit 1
    fi
    echo "== library: $so"
    file "$so" || true
    ls -l "$so"
    jni="$root/android/game/src/main/jniLibs/$abi"
    mkdir -p "$jni"
    cp "$so" "$jni/"

    sdl_src="$(find "$game_build/_deps" -maxdepth 1 -type d -name 'sdl*-src' -print -quit)"
    java_dir="$sdl_src/android-project/app/src/main/java/org/libsdl"
    if [[ ! -d "$java_dir" ]]; then
      echo "android/build.sh: no SDL java under $java_dir" >&2
      ls -d "$game_build/_deps"/* 2>/dev/null | sed 's/^/    /' >&2
      exit 1
    fi
    rm -rf "$root/android/game/src/main/java/org/libsdl"
    mkdir -p "$root/android/game/src/main/java/org"
    cp -r "$java_dir" "$root/android/game/src/main/java/org/libsdl"
    echo "== SDL java: $(ls "$root/android/game/src/main/java/org/libsdl/app" | wc -l) files"

    gradle="${GRADLE:-gradle}"
    ndk_version="${OPENBL_NDK_VERSION:-${ANDROID_NDK_HOME:-}}"
    ndk_version="${ndk_version##*/}"
    args=()
    if [[ -n "$ndk_version" ]]; then
      args+=("-POPENBL_NDK_VERSION=$ndk_version")
    fi
    ( cd "$root/android" && "$gradle" --no-daemon --stacktrace "${args[@]}" :game:assembleRelease )
    apk="$root/android/game/build/outputs/apk/release/game-release.apk"
    if [[ ! -s "$apk" ]]; then
      echo "android/build.sh: no signed release APK at $apk (release signing is required)" >&2
      exit 1
    fi
    ls -l "$apk"
    echo "== APK: $apk"
    ;;
  game-all)
    "$0" game-configure
    "$0" game-native
    "$0" game-apk
    ;;
  apk)
    so="$(find "$build" -name "libopenbl_probe.so" -print -quit)"
    if [[ -z "$so" ]]; then
      echo "android/build.sh: no libopenbl_probe.so under $build (run the native phase)" >&2
      exit 1
    fi
    echo "== library: $so"
    file "$so" || true
    ls -l "$so"
    jni="$root/android/app/src/main/jniLibs/$abi"
    mkdir -p "$jni"
    cp "$so" "$jni/"

    # SDL's Java side, from the source this build fetched (cmake/Dependencies.cmake).
    sdl_src="$(find "$build/_deps" -maxdepth 1 -type d -name 'sdl*-src' -print -quit)"
    java_dir="$sdl_src/android-project/app/src/main/java/org/libsdl"
    if [[ ! -d "$java_dir" ]]; then
      echo "android/build.sh: no SDL java under $java_dir" >&2
      ls -d "$build/_deps"/* 2>/dev/null | sed 's/^/    /' >&2
      exit 1
    fi
    rm -rf "$root/android/app/src/main/java/org/libsdl"
    mkdir -p "$root/android/app/src/main/java/org"
    cp -r "$java_dir" "$root/android/app/src/main/java/org/libsdl"
    echo "== SDL java: $(ls "$root/android/app/src/main/java/org/libsdl/app" | wc -l) files"

    gradle="${GRADLE:-gradle}"
    # Tell Gradle which NDK built the library, so it does not choose another one
    # out of the SDK and complain about the ABIs.
    ndk_version="${OPENBL_NDK_VERSION:-${ANDROID_NDK_HOME:-}}"
    ndk_version="${ndk_version##*/}"
    args=()
    if [[ -n "$ndk_version" ]]; then
      args+=("-POPENBL_NDK_VERSION=$ndk_version")
    fi
    ( cd "$root/android" && "$gradle" --no-daemon --stacktrace "${args[@]}" :app:assembleDebug )
    apk="$root/android/app/build/outputs/apk/debug/app-debug.apk"
    ls -l "$apk"
    echo "== APK: $apk"
    ;;
  all)
    "$0" configure
    "$0" native
    "$0" apk
    ;;
  *)
    echo "usage: android/build.sh [configure|native|apk|all|game-configure|game-native|game-apk|game-all]" >&2
    exit 2
    ;;
esac
