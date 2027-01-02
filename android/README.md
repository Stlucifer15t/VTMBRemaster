# Android

[Download the community release](https://github.com/Stlucifer15t/VTMBRemaster/releases/latest) · [Install, update and use the touch controls](RELEASE.md)

## Testing the game APK

The signed `game-release.apk` (`org.openbl.game`) targets 64-bit ARM Android 8.0 and
newer. Supply your own PC game files. The default renderer uses OpenGL ES 3.1 shaders;
the prop shader also requires `GL_OES_sample_variables`. Driver support varies. The
optional single-sample shader is limited to Mali-G52 devices with buffer textures.
It handles eligible opaque surfaces outside dynamic lights' reach and water views
with no dynamic lights. Lamp shadows, nearby lights and uncertain bounds keep the full path.
`--full-world-shader` disables this optimization for comparisons.

For a device comparison, use the same save, camera direction, renderer, resolution
and graphics settings. Record at least 30 seconds inside and 30 seconds on a busy
street. Check the transition in both directions and report the first and repeat load
times separately. Check Settings in both landscape orientations and verify Pause is
unobstructed with Show FPS enabled, including with a custom button layout. For
Ocean House, report the grounds by the trailer, lobby and basement separately.
Check that the lights still fall on the trailer and that you can crawl through
the broken basement wall after a thrown prop hits you. For Santa Monica, test
the sewers separately from the streets and check the reflections while turning.

For feedback include the APK version, phone model, Android version, `renderer:`,
`options: video`, `performance:`, `frame pacing:` and `player sample:` lines from the latest run in
`Download/VTMBRemastered/log.txt`. Remove personal paths before sharing. Keep
dialogue and gameplay results separate.

## Diagnostic probe

Milestones 1 and 2 of [docs/ANDROID_GLES.md](../docs/ANDROID_GLES.md): a program that opens a
window on the phone, clears it, and writes down what the device says about itself; and, when a
game folder is found, mounts the game filesystem and logs what it mounts (no drawing).

## Building

```sh
ANDROID_NDK_HOME=/path/to/ndk bash android/build.sh        # -> the APK path it prints
```

Needs the NDK (r26 or newer), CMake ≥ 3.25, Ninja, JDK 17 and Gradle. GitHub Actions runs
exactly this in [`.github/workflows/android.yml`](../.github/workflows/android.yml) and
uploads the APK as an artifact, which is how the build reaches a phone: there is no PC in
the loop, so the artifact is downloaded on the phone and installed from there.

`build.sh` does four things, in the order a failing line names them: configures the tree for
`arm64-v8a` with the GLES backend only (`-DOPENBL_RHI_VULKAN=OFF`, which is why no shader
compiler, no volk, no VMA and no CPython are built at all — §1, §6, §8), builds
`libopenbl_probe.so`, copies SDL's own Java out of the SDL source that CMake fetched (so this
repository holds no vendored third-party source, and the Java always matches the pinned tag),
and lets Gradle pack the `.so`, the Java and the manifest.

Generated, and ignored: `app/src/main/jniLibs/` and `game/src/main/jniLibs/` (the
libraries) and `app/src/main/java/org/libsdl/` / `game/src/main/java/org/libsdl/` (SDL's
Java).

Signing and versions: `android/common.gradle` signs both APKs with the universal OpenBL
release key when `OPENBL_KEYSTORE_FILE`, `OPENBL_KEYSTORE_PASSWORD`, `OPENBL_KEY_ALIAS` and
`OPENBL_KEY_PASSWORD` are set (CI reads them from repository secrets; a local copy is picked
up from `~/.config/openbl/`). The keystore and passwords are never committed. The probe's
`versionCode` is the full Git revision count. The game adds 2000 to that count so that
phones running the signed v3002 baseline can keep their data when updating. Both use
`0.1.<versionCode>` as their `versionName`.

## What is here

- `build.sh` — the whole build.
- `app/src/main/AndroidManifest.xml` — GLES 3.0 required, `MANAGE_EXTERNAL_STORAGE` for
  reading the user's own install (§7), the activity, the fullscreen theme.
- `app/src/main/java/org/openbl/probe/VTMBProbeActivity.java` — names the native library.
  SDL3 is built static, so SDL's default `{"SDL3", "main"}` is wrong here.
- `app/build.gradle` — `minSdk` 26 (§1: a Vulkan 1.1 phone runs Android 8+), one ABI, and no
  CMake of its own: Gradle only packs what `build.sh` built.

## Running it

Open the app and wait about fifteen seconds: it draws the frame clear colour
(RGB 13 13 18), then writes its log and closes. Files land in
`Android/data/org.openbl.probe/files/VTMBProbe/` and, when all-files access is granted in
Settings, in `Download/VTMBProbe/`: `log.txt` and `probe.png` (§7 says why both, and where
the log goes if neither is writable). The same lines are in `logcat` under the tag `VTMBProbe`:

```sh
adb logcat -s VTMBProbe     # only if a computer is ever attached; it is not needed
```

The log is the deliverable: §9 lists the lines that decide §6 (GLES level), §4.5 (texture
formats) and §1.1 (whether the existing Vulkan backend could run here after all).

## Milestone 2: mount the game

Open the app: a folder picker appears (it asks for all-files access first if that is not
granted yet). Navigate to the Bloodlines install folder — the one that holds `Vampire/` (or
open `Vampire/` itself) — and tap **Select this folder**. The path is saved to `gamedir.txt`
in the app's files folder and the probe mounts `GameFileSystem`, logs archives, loose files,
patches, `fs which` answers and timings to `log.txt`, and exits without drawing. Cancelling
the picker starts the probe without changing `gamedir.txt`.

You can also skip the picker: put the install folder's path on the first line of `gamedir.txt`
in the app's external files folder, `Download/VTMBProbe/` or `Download/`, or let the probe
find `Vampire/` in one of those folders. Optionally put arguments in `args.txt` in the same
folders, one per line, e.g.:

```
--game
/storage/emulated/0/Download/Vampire-The-Masquerade-Bloodlines
--mod
Unofficial_Patch
```

Without a game folder (and if you cancel the picker) it still runs the Milestone 1 probe.
