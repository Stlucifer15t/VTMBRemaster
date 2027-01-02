# OpenBL

OpenBL is an open-source, clean-room engine reimplementation that runs *Vampire: The Masquerade – Bloodlines* (2004) using the game data from your own retail, Steam or GOG copy.

The goals:

- **Faithful.** Reproduce the original game's behaviour 1:1, verified against the original executable.
- **Modern.** 64-bit, Vulkan and Direct3D 12 renderers, modern lighting.
- **Portable.** The Android game uses OpenGL ES 3.1 shaders. Vulkan is also available on supported drivers.
- **Moddable without limits.** Clans, items, disciplines and other content live in open registries. Mods add new entries instead of overwriting existing ones.
- **Complete.** Restore Troika's cut multiplayer mode, including hunter abilities and a human faction.

OpenBL is an unofficial fan project. It is not affiliated with or endorsed by Paradox Interactive, Activision or Valve. It contains no game assets: you need a legitimate copy of the game.

## Status

Phase 0 (game data formats) is complete; Phase 1 (rendering and the map viewer) is in progress. See [docs/ROADMAP.md](docs/ROADMAP.md).

What works today:

| Component | State |
|---|---|
| VPK archives (read and write) | Verified against all 15 archives of the Steam release |
| Virtual filesystem (loose files over packs, override order) | Working |
| Textures (`.tth`/`.ttz`, VTF 7.1, DXT decoding) | Verified against all 10,909 textures of the Steam release |
| Materials (`.vmt`, KeyValues text) | Verified against all 11,052 materials of the Steam release |
| Model geometry (`.mdl` v2531, `.vtx` v107) | Verified against all 4,255 models of the Steam release; animations not yet |
| Maps (`.bsp` v17: faces, displacements, static props, entities, pakfile) | Verified against all 101 maps of the Steam release |
| `openbl-cli` inspection tool | Working |
| The game, `VTMBRemastered`: window, input, Vulkan backend | Draws maps with textures, lightmaps, props, animated NPCs, the sky and placeholder water |
| Vulkan 1.1 devices and imported drivers | Accepted: `VK_KHR_dynamic_rendering` + `VK_KHR_synchronization2`, optional BC textures, `--vulkan-driver PATH` |
| Android port | Signed arm64 game APK, landscape touch controls, native Settings and gameplay tested on Mali-G52 — [Android guide](android/RELEASE.md) |

### Android port

**[Download the community release](https://github.com/Stlucifer15t/VTMBRemaster/releases/latest) · [Installation, controls and known limitations](android/RELEASE.md)**

Choose `game-release.apk` for a 64-bit ARM phone running Android 8 or newer. Supply the game data from your own PC copy. GitHub Actions builds and signs the APK. New commits advance the game version, so builds from the same signing key can update in place. The [rolling build](https://github.com/Stlucifer15t/VTMBRemaster/releases/tag/android-game) follows successful builds on `main`.

**Quick tips:** Set your crosshair in **Options → Gameplay**. Tap the pistol to see your weapons and ammunition, then tap a row to equip it. Tap the red ankh to choose a discipline or blood pack, then tap the bat (**Cast**) to use it. Tap **Crouch** once to sneak and again to stand. Double-tap to skip a hint when prompted. In supported theatre scenes, double-tap or hold the top-right skip control.

| Milestone | State |
|---|---|
| **1** — the APK opens, clears the screen, writes a log file | Done; log from the TECNO CK6 (Mali-G52 MC2, Android 14) in the docs |
| **2** — finds the game folder and lists what it mounts | Done; in-app folder picker, `gamedir.txt`, `args.txt`; mount log verified on the phone |
| **2.5** — per-draw tables in an `RGBA32UI` texture (GLES has no SSBOs) | Done; the same shaders run on Vulkan and GLES, desktop guard green |
| **3** — one textured map with lightmaps on GLES | Launches and loads on the phone; landscape, sampler-limit fix and universal signing/versioning in place |
| **4** — props, NPCs and sky | Running on the test phone; see [rendering notes](docs/ANDROID_GLES.md) |
| **5** — touch: looking around and walking | Movement, aiming, customizable controls, inventory, weapons and disciplines |

Developers can use the separate [diagnostic probe](android/README.md#diagnostic-probe) to check driver and folder access.

## Building

Requirements: CMake 3.25+, Ninja, and a C++20 compiler (MSVC 19.40+, Clang 17+ or GCC 13+). Builds are 64-bit only. To run the game you need a GPU and driver with Vulkan 1.1 (with `VK_KHR_dynamic_rendering` and `VK_KHR_synchronization2`) or Vulkan 1.3; the Vulkan SDK is **not** required.

The first configure downloads pinned versions of the dependencies: zlib, minimp3 (public domain, MP3 voice lines), FFmpeg (LGPL, Bink movies; a prebuilt shared build on Windows, the system FFmpeg elsewhere), the CPython 2.1.3 source (PSF License; the game's scripting language, built as a static library) and doctest, plus SDL3, the Vulkan headers, volk, Vulkan Memory Allocator, GLM, glslang and SPIRV-Cross for the renderer. glslang and SPIRV-Cross are used only at build time: glslang compiles the HLSL shaders in `shaders/` to SPIR-V, and SPIRV-Cross translates that to GLSL ES for the GLES backend. Useful options:

- `-DOPENBL_BUILD_GAME=OFF` builds only the format libraries and the CLI, without any renderer dependencies.
- `-DOPENBL_USE_SYSTEM_ZLIB=ON` links the system zlib instead of building it.
- `-DOPENBL_WITH_FFMPEG=OFF` builds without FFmpeg; the Bink intro movies then can't be played.
- `-DOPENBL_RHI_OPENGL=ON` builds the OpenGL ES backend (the Android build turns it on; a desktop build can too).
- `-DOPENBL_SHADER_DATA_TEXTURE=ON` stores per-draw shader data in an `RGBA32UI` texture instead of a structured buffer (what GLES 3.0 needs).

On Windows, open a *x64 Native Tools* prompt for Visual Studio, then run:

```sh
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

On Linux, use the `linux-debug` preset instead.

### Android

The [Android workflow](.github/workflows/android.yml) builds the arm64 game with both GLES and Vulkan, checks signing and page alignment, and runs the Android and desktop regression suites. Its game build phases are equivalent to:

```sh
ANDROID_NDK_HOME=/path/to/ndk bash android/build.sh game-all
```

The game requires release signing. See [android/README.md](android/README.md) for device testing, signing, versioning and the separate GLES probe.

### Tests against real game data

Integration tests and the CLI read the game location from `OPENBL_GAME_DIR`. Point it at either the install root or its `Vampire` folder:

```powershell
$env:OPENBL_GAME_DIR = "C:\Steam\steamapps\common\Vampire The Masquerade - Bloodlines"
ctest --preset windows-debug
```

When the variable is unset, the integration tests are skipped.

## Using openbl-cli

```sh
openbl-cli fs stat                        # list mounted archives and file counts
openbl-cli fs which dlg/hollywood/isaac.dlg  # show which archive or loose file provides a path
openbl-cli fs cat python/vamputil.py      # print a file from the merged view
openbl-cli vpk extract pack103.vpk out/   # extract one archive
openbl-cli tex info materials/brick/bradwllb            # texture format, size, mips, damage
openbl-cli tex export materials/brick/bradwllb out.tga  # decode the largest mip to TGA
openbl-cli mat info brick/bradwllb                      # shader, parameters, proxies, warnings
openbl-cli mdl info character/npc/common/cop/cop        # bones, textures, meshes, triangles
openbl-cli mdl export character/npc/common/cop/cop cop.obj  # geometry to OBJ (LOD 0)
openbl-cli bsp info sm_pier_1                           # faces, props, materials, entity classes
openbl-cli bsp export sm_pier_1 pier.obj                # world geometry to OBJ
openbl-cli sim sm_hub_1 20                             # run a map's entity I/O for 20 s, printing each input
```

## Playing: VTMBRemastered

Start `VTMBRemastered` (built in `src/app/` of the build folder). It opens the main menu, with New Game, Load Game, [Mods](docs/MODS.md) and Options. It finds the game by itself if it is installed once, and otherwise asks for its folder the first time; Mods in the main menu can change it later ([docs/MODS.md](docs/MODS.md#game-folder)). Started from the desktop it writes its messages to `log.txt` in its user folder (`%APPDATA%\OpenBL\OpenBL` on Windows).

The options below are for looking at maps and for tests.

```sh
VTMBRemastered --map ch_lotus_1                        # fly through a map, starting at the player start
VTMBRemastered --map sm_pier_1 --pos 3700 -700 -230 --angles -5 0 --screenshot pier.png
VTMBRemastered [--game DIR] [--map NAME] [--show TARGETNAME]... [--npc-sequence NAME] [--pose NAME=VALUE]... [--flex CONTROLLER=VALUE]... [--pos X Y Z] [--angles PITCH YAW] [--light-scale F]
              [--fov DEG] [--size WxH] [--fullbright] [--no-fog] [--no-light-styles] [--no-props] [--no-characters]
              [--screenshot out.png [--frames N]] [--time T] [--sequence N [--fps F]] [--shots FILE --out DIR] [--validation] [--vulkan-driver PATH] [--no-vsync]
```

Without `--map` it shows the main menu.

Controls: hold the right mouse button to look around, **WASD** to move, **E**/**Q** (or **Space**/**Ctrl**) to go up and down, **Shift** to move faster, the mouse wheel to change speed, **V** to walk through the map's collision instead of flying (as in the game: the mouse turns the view with no button held, **Space** jumps, **Ctrl** crouches, **Shift** walks slowly, **E** uses doors, buttons and switches and talks, the mouse wheel selects a discipline and the right button uses it, **F8** ends them, **Z** switches between first and third person, the left button readies the fists and attacks (Z then holsters them); **V** again to fly; `--walk` starts walking at the player start, `--third-person` in third person), **C** to copy the current view as `--pos X Y Z --angles PITCH YAW` (also printed, with a ready `--shots` line), **P** to pause the scene clock (animations, light styles, particles), **Esc** to quit. **P** and **V** do nothing while text is being typed (a computer's terminal, a save's or the new character's name). With `--map`, the window title shows the position, angles, frame rate and speed.

`--screenshot` renders N frames, saves the back buffer as a PNG, and exits. `--time` fixes the scene clock at T seconds, so animated materials and light styles render the same way every time; `--sequence N` then writes N frames, `1/F` seconds apart (default 30 fps), as `out_000.png`, `out_001.png`, …. `--fov` uses the game's convention (horizontal at a 4:3 aspect; default 75). `--shots` renders a list of camera positions to PNGs; together with `openbl-cli image compare` it is used to compare OpenBL against the original game (see [docs/PARITY.md](docs/PARITY.md)). `--show` draws a `StartHidden` brush entity anyway (like `ent_fire NAME ScriptUnhide` in the game). `--input door1,Open` sends an input to the map's entities when it starts (`TARGET,INPUT[,PARAM[,DELAY]]`, repeatable), like the game's `ent_fire`. `--validation` enables the Khronos validation layer, if it's installed (it ships with the Vulkan SDK). `--vulkan-driver PATH` loads an imported Vulkan loader/driver (a PanVK build for Mali, say) instead of the system one; the same path can be put in `vulkan_driver.txt` in the user folder.

## Related projects

- [otonomy/vampire-decomp](https://github.com/otonomy/vampire-decomp) — a byte-for-byte decompilation of the game's `vampire.dll` and `client.dll` (game code, not the engine or renderer). Useful as a reference for game-logic behaviour; OpenBL's renderer and engine are its own.

## Contributing

Read [docs/LEGAL.md](docs/LEGAL.md) before contributing. Clean-room rules apply to everyone. After that, see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

The engine source code is licensed under [GPLv3](LICENSE). This license covers OpenBL's code only, never the game's data.
