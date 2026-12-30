# Running the viewer on Android arm64 with OpenGL ES

Plan for porting `VTMBRemastered`'s map-viewer path to Android (arm64) on the user's phone,
which is **Mali** (Exynos / Dimensity / Tensor) and offers **Vulkan 1.1** — so it needs a
**GLES** `rhi::Device` backend as the floor, while the Vulkan backend also accepts 1.1
devices with the dynamic-rendering and synchronization2 extensions and can load an imported
driver (§1).

**Device decisions (2026-12-27, from the user).** GPU family Mali; the backend must run on
**plain GLES 3.0** (so a 3.1-only feature may not be depended on, though it may be used when
present — see §6); the game install is reached with **all-files access**
(`MANAGE_EXTERNAL_STORAGE`, granted in Settings for a sideloaded APK), not by copying the
files into the app's folder; and Milestone 1 is approved **with** the Vulkan-extension probe
of §1.

Every claim is marked:

- **VERIFIED** — read in this repository at the file:line given, or in the pinned
  dependency's source. No device was involved.
- **UNVERIFIED** — expected, but it needs a phone log or a build to be believed.

Milestone 1 (§9) is now in the tree — `src/probe`, `src/rhi/opengl`, `android/`,
`.github/workflows/android.yml` — and §11 says what is in it and how each part was
checked without a phone. Nothing else is implemented. No game files and no
original-engine code are involved; [LEGAL.md](LEGAL.md) applies to all of it (the port
reads only the user's own install and OpenBL's own code).

**Terms and state.** The branch base is the single commit `1669a59` (reversed depth), 865
files, and there is no `.github/workflows` in the repository yet. What the project calls the
map viewer is `VTMBRemastered --map NAME` with `--pos`, `--angles`, `--screenshot`, `--shots`,
`--frames`, `--time` (`README.md`, `docs/ROADMAP.md` Phase 1: "Program (first a map viewer)");
`openbl-cli` reads formats but draws nothing (`-DOPENBL_BUILD_GAME=OFF`, `README.md`). So the
Android target is the `VTMBRemastered` executable built for `arm64-v8a`, started in `--map`
mode, and its screenshot path is the phone's way of answering "does it look right" without a
PC.

## 1. Why GLES is the floor (and Vulkan 1.1 is kept, not killed)

GLES is the fallback every Android GPU has; the Vulkan backend is kept and now accepts
**Vulkan 1.1** devices as well as 1.3. `src/rhi/vulkan/vulkan_device.cpp` asks a physical
device for either:

- Vulkan 1.3 core (`dynamicRendering`, `synchronization2`), or
- Vulkan 1.1 with the `VK_KHR_dynamic_rendering` and `VK_KHR_synchronization2` extensions
  enabled and their features set — the same two features the backend records with,

plus `VK_KHR_swapchain`, a graphics+present queue, and a 1.1 loader. `textureCompressionBC`
is **optional**: when the device lacks it, `Device::supports_format` says so and
`render/texture_upload.cpp` decodes DXT1/3/5 to RGBA8 (§4.5). Shaders are compiled for
`--target-env vulkan1.1` (SPIR-V 1.3), so the same SPIR-V runs on 1.1 and 1.3 devices.
An **imported driver** (a PanVK build for Mali, say) can be loaded instead of the system
loader: `--vulkan-driver PATH`, or `vulkan_driver.txt` in the user folder (§1.2).

### 1.1 The M1 log and the 1.1 route

Milestone 1's probe on the TECNO CK6 (Mali-G52 MC2, Android 14) answered the question the
old gate asked:

- Stock driver (v1.r49p1): Vulkan 1.1.177, **no** `VK_KHR_dynamic_rendering`, **no**
  `VK_KHR_synchronization2`, `textureCompressionBC` no (BC1/3/7 format properties `0x0`).
  The stock driver still cannot run the backend even with the gate lowered.
- The probe's Vulkan section lists every device extension, so an imported PanVK build that
  exposes the two extensions shows up there before the app is pointed at it.

So Vulkan 1.1 is not excluded by the code any more; on a stock Mali phone it is the vendor
driver that lacks the two extensions, and a custom PanVK driver is the way around that.

**UNVERIFIED on a phone** (2026-12-27): the 1.1 path is syntax-checked against
Vulkan-Headers 1.4.363 and VMA 3.4.0, not yet run on a 1.1 driver; the probe's
`vk: a device with N extensions: CREATED` line is the first thing to read on an imported
driver. The Android APK build (`android/build.sh`) still configures
`OPENBL_RHI_VULKAN=OFF` (GLES-only probe): a cross-build has no host `glslang` for the
shaders yet (docs §9), so enabling Vulkan there needs that host tool first.

### 1.2 Imported drivers (PanVK for Mali)

Mesa's PanVK supports Bifrost v7 (Mali-G31/G51/G52/G76) at **Vulkan 1.3** upstream (it was
1.1 before commit `ba09d293e5`, "panvk: expose vulkan 1.3 on bifrost", 2026-07-27); upstream
PanVK on Bifrost is marked experimental and needs the Panfrost DRM kernel driver. Stock
Android phones use Arm's proprietary `mali_kbase` (`/dev/mali0`), which is why community
builds such as `panvk-kbase-android` package a universal `libvulkan_panfrost.so` (an ICD
for `mali_kbase`, G52 included) for loaders that accept an alternate ICD. Upstream
`textureCompressionBC` on panvk is exposed only when the SoC supports the BC formats
(`cbde0ec2dc`, 2025-03-26), so the optional-BC path above is required.

How the app loads an imported driver:

- `VulkanOptions::driver_path` (empty: system loader). SDL is told with
  `SDL_Vulkan_LoadLibrary(path)` for the surface, and volk gets the library's
  `vkGetInstanceProcAddr` through `volkInitializeCustom` (`vulkan_device.cpp`).
- On the command line: `--vulkan-driver PATH`; on a phone, put the path in
  `vulkan_driver.txt` beside `gamedir.txt` in the app's user folder.
- Caveats: an ICD `.so` (exports `vk_icdGetInstanceProcAddr`, not `vkGetInstanceProcAddr`)
  needs a Vulkan loader/wrapper in front of it (Mesa's loader with `VK_ICD_FILENAMES`, or a
  libadrenotools-style hook); Android's linker namespace also blocks `dlopen` of libraries
  from writable app storage on modern releases, so a driver shipped in the APK's native
  library directory or loaded through a hook is the practical route. Neither is wired up
  here; the option loads a full loader/driver library by path.

**VERIFIED** `docs/ARCHITECTURE.md:48-60` (decision 4): the RHI was *designed* for two
backends, "Vulkan (Windows and Linux) and Direct3D 12 (Windows)", and its prose already maps
each concept onto a second API ("a Vulkan descriptor set or a D3D12 descriptor table", "push
constants (root constants in D3D12)", "DXC will produce DXIL"). **No D3D12 backend exists in
the tree** — grepping `d3d12|dxgi` over `src`, `tools`, `cmake` finds only comments about
Direct3D *behaviour* (`RENDERING.md:393`'s winding, `character_renderer.cpp`) — so a GLES
backend would be the second implementation of a seam that was drawn for one, and the D3D12
plan is the closest thing to a written guide for it.

## 2. Where the graphics API actually lives

**VERIFIED** by grepping the tree for `vk`, `Vk`, `vulkan`, `volk`: 21 files, but the API
is really touched in only four places.

| Place | What it holds |
|---|---|
| `src/rhi/vulkan/vulkan_device.cpp` (2,407 lines) + `vma_impl.cpp` | Everything Vulkan. 416 API references. The only backend. |
| `src/rhi/include/openbl/rhi/vulkan.hpp` (22 lines) | `VulkanOptions{validation, vsync}`, `create_vulkan_device(Window&)`. |
| `src/platform/window.hpp:191-193`, `window.cpp:4, 420-434` | `vulkan_instance_extensions()` and `create_vulkan_surface()` through SDL3; the window is created with `SDL_WINDOW_VULKAN` (`window.cpp:187`). |
| `src/app/main.cpp:125, 14860`, `src/editor/main.cpp:10, 130-132` | The two call sites that make a device. |

`src/render/**`, `src/ui/**`, `src/formats/**`, `src/sim/**` include no Vulkan header —
the RHI's own comment says the interface is the boundary
(`docs/ARCHITECTURE.md` decision 4, `src/rhi/include/openbl/rhi/rhi.hpp:3-5`). That is the reason this port is
possible at all.

What the renderers *do* assume, in prose rather than in code:

| Assumption | Where | GLES answer |
|---|---|---|
| Depth is reversed: 1 at near (2 units), 0 at far (65,536), cleared to 0, greater kept | `render/projection.hpp:1-10`, `rhi.hpp:150`, compare at `vulkan_device.cpp:1113` | Keep it; see §4.3. |
| Clip space's +Y is down, so each caller flips `projection[1][1]` | `main.cpp:1191, 4463, 4747`, `camera.cpp:42`, `character_renderer.cpp:2447`, `lamp_shadows.cpp:84`, `editor/preview.cpp:166`, `editor/map_view.cpp:547` | Keep it; SPIRV-Cross negates `gl_Position.y` for us (§5). |
| Source's clockwise winding stays clockwise in that flipped space | `world_renderer.cpp:124-127` (`kFrontCounterClockwise = false`) | The y-flip reverses it; the backend swaps the front face. |
| Cube faces are stored +X, -X, +Y, -Y, +Z, -Z in Source's world axes, and sphere maps are resampled with Vulkan/D3D face axes | `texture_upload.cpp:42-46`, `material_system.cpp:128-131` | GL's cube face axes differ per face; the backend flips the rows/layers it uploads (§4.6). |
| Pixel shaders encode gamma themselves; no sRGB formats are used | `rhi.hpp:77-80`; no `create_texture` call anywhere asks for `*_sRGB` (grep) | Same: plain `GL_RGBA8`, `glEnable(GL_FRAMEBUFFER_SRGB)` never used. |
| Textures are BC1/2/3 as shipped | `texture_upload.cpp:15-31, 48-52` | **Decode to RGBA8 instead** (§4.5). |

Shader sources: 30 `.hlsl` + 4 `.hlsli`, compiled by 72 `openbl_add_shader` calls
(`cmake/Shaders.cmake`, `src/{render,rhi,app,editor}/CMakeLists.txt`). 50 `create_pipeline`
sites, 30 `create_render_target` sites, 49 `create_bind_group` sites.

## 3. The RHI surface, method by method

`rhi::Device` (`src/rhi/include/openbl/rhi/rhi.hpp`) — what a GLES backend must answer.

| RHI | Vulkan today | GLES 3 |
|---|---|---|
| `create_buffer` (`rhi.hpp:258`) | `vkCreateBuffer` + VMA + a staging copy (`vulkan_device.cpp:782-810`) | `glCreateBuffers`, `GL_STATIC_DRAW`; `glNamedBufferData` is not in ES, so `glBindBuffer`+`glBufferData`. |
| `create_texture` (`rhi.hpp:260`) | `vkCreateImage` + `vkCmdCopyBufferToImage` (`:820-888`) | `glTextureStorage2D` is DSA (not in ES 3.x); use `glTexImage2D` per mip, `glPixelStorei(GL_UNPACK_ALIGNMENT, 1)`. |
| `begin_uploads` / `end_uploads` (`:266-267`) | one batched command buffer, one wait (`:741-780`, `kUploadBatchBytes` 64 MB) | Keep the batching idea: append CPU-side, upload in one burst, `glFinish`-free (driver syncs per object); a fence if a device proves slow. |
| `create_sampler` (`:268`) | `VkSampler` (immutable) | `GL_SAMPLER_OBJECT` (`glGenSamplers`) — ES 3.0 core. `max_anisotropy` needs `GL_EXT_texture_filter_anisotropic`; clamp to its `MAX_TEXTURE_MAX_ANISOTROPY_EXT`. |
| `create_render_target` (`:277-280`) | colour/depth images + MSAA images + a depth copy, resolve modes AVERAGE and SAMPLE_ZERO (`:900-1000`, `:421-445`) | An FBO. Textures for colour (so it can be sampled); `GL_DEPTH_COMPONENT32F` texture for depth, so `depth_texture()` is free (§4.4). MSAA: `glRenderbufferStorageMultisample` + `glBlitFramebuffer` to resolve. `RGBA16_Float` targets need `EXT_color_buffer_float` (or `_half_float`) — query, and fall back to the window format if missing. |
| `create_pipeline` (`:281`) | `vkCreateGraphicsPipelines` with dynamic rendering (`:1045-1150`) | Compile + link ESSL, then set the uniforms/attributes. State (blend, depth, cull, MSAA sample count) is recorded per pipeline object and applied in `set_pipeline`. |
| `create_bind_group` (`:283`) | a `VkDescriptorSet`: sampler at binding 0, N textures at 1..N (`:1007-1010`, `:1159-1200`) | Nothing persistent: a bind group is the *list* of (unit → texture, sampler). `set_bind_group` becomes `glBindTextureUnit` + `glBindSampler`. 15 units is the maximum in use (`world_renderer.cpp:1037, 1055`) — ES 3.0 guarantees only 8 fragment units, ES 3.1/3.2 16 (§6). |
| `begin_frame` / `end_frame` (`:287-289`) | acquire + submit + present, 2 frames in flight (`:1228-1250`, `:1386-1450`) | `eglMakeCurrent` once; draw into the window-sized offscreen FBO; `end_frame` blits it to the default framebuffer with the Y flip (§4.3) and calls `eglSwapBuffers`. Surface loss / rotation → resize the FBOs. |
| `frame_width/height`, `color_format`, `depth_format` (`:291-294`) | swapchain extent, `D32_SFLOAT` (`:736-739`) | window surface size; report `RGBA8_UNorm` + `D32_Float` after checking the surface format. |
| `set_output_gamma` (`:300`) | a last pass over the frame (`:1485-1520`) | same pass, same shader. |
| `set_msaa` / `msaa` (`:306-307`) | up to 8 samples, resolved (`:1197-1220`) | `GL_MAX_SAMPLES` (usually 4 on mobile). Propose 4 max; MSAA off is a legitimate mobile default. |
| `prepare_float_targets` (`:311`) | builds the float pipeline variant early | same idea; the variant is a `#define`, §5. |
| `set_vsync` (`:315`) | present mode mailbox/immediate/fifo (`:1874-1883`) | `eglSwapInterval(1 or 0)`. EGL has no immediate present mode, so --no-vsync may only reduce the wait, not beat the panel. **UNVERIFIED.** |
| `request_capture` / `take_capture` (`:319-320`) | a readback buffer + `vkDeviceWaitIdle` (`:1451-1475`) | `glGetTexImage`-style readback is absent; either sample the target with a shader or make the capture pass render to an FBO and `glReadPixels` it (fastest path: read the offscreen scene target, never the swapchain). |
| `wait_idle` (`:322`) | `vkDeviceWaitIdle` | `glFinish`. |
| `CommandList::set_shader_data` (`:186-193`, `kMaxShaderDataSize` 256 KB, props need ~150 KB) | an 8 MB per-frame ring, 256 KB-aligned blocks, bound with a dynamic offset (`:244-270`, `:345-368`) | **An SSBO bound with `glBindBufferRange(GL_SHADER_STORAGE_BUFFER, 0, ring, offset, size)`** — needs ES 3.1 (§6). |
| `bind_shader_data(ShaderDataRef)` (`:189`) | rebinds the offset | same, one call. |
| `push_constants` (`:183`) | `vkCmdPushConstants`, 64 B typical, 80 B for glass (`world_renderer.cpp:1154`) | GL has none: SPIRV-Cross emits the block as a UBO (`emit_push_constant_as_uniform_buffer`, verified in `spirv_glsl.hpp:120`), refreshed per draw from a small ring of buffer ranges. |
| `set_scissor` top-left origin (`:192`) | `VkRect2D` | `glScissor(x, H - y - h, w, h)`. |
| `draw_indexed` with 32-bit indices (`:193`, `:323`) | `VK_INDEX_TYPE_UINT32` | `glDrawElements(GL_TRIANGLES, n, GL_UNSIGNED_INT, ...)` — ES 3.0 core. |
| `begin_/resume_/end_render_target`, `clear_depth` (`:198-205`) | dynamic rendering with LOAD/CLEAR + stored depth for resumption (`:380-520`) | bind/keep the FBO; the load-ops map to "skip the clear"; `resume` is a no-op in GL (contents stay). |
| `copy_to_cube_face`, `generate_mips` (`:211`, `:214`) | `vkCmdBlitImage` into one cube layer; a chain of `vkCmdBlitImage` half-size steps for the mips (`:528-585`) | bind the cube face to an FBO and blit/draw with the face-orientation fix, then `glGenerateMipmap(GL_TEXTURE_CUBE_MAP)` (§4.6). |
| `record_parallel` (`:225-230`) | secondary command buffers recorded on the job pool (`:2247-2300`) | **Do not override it.** The interface's default already runs the parts serially, which is a legal implementation. GLES contexts are per-thread, so this is how the port starts; the CPU-side work (posing, culling, light tables) keeps its threads. |
| `format_is_block_compressed`, `format_image_size` (`rhi/format.cpp`) | BC sizes | Same, or 0 by making the GLES device report "no BC" (§4.5). |

## 4. The seven things that genuinely need designing

### 4.1 Shader code: only `spirv` exists

`rhi::ShaderCode` (`rhi.hpp:113-115`) carries `std::span<const std::uint32_t> spirv` and
nothing else. A GLES device cannot consume SPIR-V. Two ways in:

- **(a) Chosen:** at build time run the *same* glslang step, then SPIRV-Cross
  SPIR-V → GLSL ES, and embed `.h` arrays like today. `openbl_add_shader` grows a second
  output; `ShaderCode` grows `std::span<const char> glsl_es` plus a `version`/entry name.
  The HLSL stays the single source of truth, and the desktop path does not change at all.
- (b) Write ESSL by hand for a subset — not viable: 72 entry points, 30 files.

### 4.2 One device, two backends, one build

New `src/rhi/gles/{gles_device.cpp,gl_loader.cpp}`, `openbl::rhi::create_gles_device`,
`src/platform` grows `Window::gl_context` support (`SDL_GL_CreateContext`, which needs
`SDL_WINDOW_OPENGL` instead of `SDL_WINDOW_VULKAN`: `window.cpp:187`). Selection is an
option (`--backend gles|vulkan`, plus "gles" whenever `ANDROID`), the desktop presets keep
building Vulkan, and `ctest` keeps its meaning. `docs/ARCHITECTURE.md` decision 4 gains a
line.

### 4.3 Depth, Y, winding, scissors — all decided once

With the source of truth being HLSL compiled through SPIR-V to ESSL, SPIRV-Cross already
has the two knobs (`Options::vertex::fixup_clipspace` and `::flip_vert_y`, verified in
`spirv_glsl.hpp:173-184`; their command line names are `--fixup-clipspace` and
`--flip-vert-y`, `main.cpp:1032, 1731-1732, 1484-1485`):

- `vertex.fixup_clipspace = true` rewrites `z` from Vulkan's `[0,w]` to GL's `[-w,w]`.
  Combined with the default `glDepthRangef(0,1)` the window depth works out to exactly
  `z/w` of the Vulkan value, so **reversed depth and every `P[3][2]/(depth + P[2][2])`
  read-back keep working unchanged** (`RENDERING.md#depth`).
- `vertex.flip_vert_y = true` makes GL's framebuffer behave like Vulkan's (row 0 = top), so
  the dozen or so shaders that read `SV_Position` in the pixel stage (world, water, rain and
  its cover, `prop.hlsl:259`'s dudv read, AO, light shafts, floor gloss, wet reflections,
  footsteps, glass debris, detail, skinned)
  need no changes, and CPU-side screen rectangles stay right.
  Consequence: the offscreen image is upside down on the panel, so the backend presents it
  with one flipped blit at `end_frame` (§3, `begin_frame`).
- That y-flip reverses triangle orientation → the backend inverts `front_counter_clockwise`
  and the cull face; `world_renderer.cpp:124-127`'s reasoning then still holds.
- `set_scissor` is top-left in the interface (`rhi.hpp:192`) → `y_gl = height - y - h`.

Test that this whole block is right: the decal test the current `main` was made for —
graffiti on `bp_chase_1` walls must not blink (commit 1669a59, `RENDERING.md#depth`).

### 4.4 Depth as a texture

`RenderTarget::depth_texture()` (`rhi.hpp:95`) is how ambient occlusion, soft
particles, water and glass read the scene (`vulkan_device.cpp:462-503` resolves or copies
`D32_SFLOAT`). In GL the depth attachment *is* already a `GL_DEPTH_COMPONENT32F` texture:
sample it with a plain `sampler2D`, filter `GL_NEAREST` (depth textures are not filterable
in ESSL 3.0), and skip the copy entirely. With MSAA the copy is real: `glBlitFramebuffer`
of `GL_DEPTH_BUFFER_BIT` from the multisampled FBO to a depth texture (ES 3.0 allows it for
identical formats, NEAREST). **UNVERIFIED** on the device; the fallback is a small export
pass into an `R16F`/`R32F` texture (`OES_texture_float_linear` needed for filtering; the
engine only taps with `texelFetch`-like nearest reads).

### 4.5 Compressed textures

`texture_upload.cpp:15-31` uploads DXT1/3/5 as BC1/2/3 straight to the GPU for single-face
textures (`:48-52`), and only cube maps and other formats go through
`formats::decode_to_rgba8` (`:60-70`, `src/formats/image_decode.hpp:16`). **VERIFIED** on
this device's M1 log: stock Mali-G52 has no BC formats (`vk format BC1/BC3/BC7` all
`0x0`, and GL has no `GL_EXT_texture_compression_s3tc`), so the decoded path is the path
here. The Vulkan device no longer requires `textureCompressionBC`: it reports BC through
`Device::supports_format`, and `prepare_vtf` decodes to RGBA8 when the device says no.
What Mali does have in hardware is **ETC2/EAC** (mandatory in ES 3.0) and **ASTC**
(`GL_OES_texture_compression_ASTC`, near-universal on Android 9+; the M1 log lists it).
ETC2 is the format for a transcode step, and BC3 → EAC RGBA8 is a byte-for-byte equal size.

Plan, cheapest first:

1. Ask the device: a new `Device::supports_format(Format)`; report BC false → the same
   `prepare_vtf` takes its existing decoded path (`can_decode_to_rgba8` already covers DXT).
   Correct on every device, and M3 works with it. Costs memory and bandwidth: BC3 is 1
   byte/texel, RGBA8 is 4.
2. Measure: log the map's texture bytes and the process RSS. `la_hub_1` has 906 textures
   (`ARCHITECTURE.md:122`), the game 10,909 in total (`README.md:24`); a hub at RGBA8 can be
   several hundred MB, which is the reason this is a milestone question and not a detail.
3. If it does not fit, transcode BC → **ETC2/EAC** once on the phone into the app's cache
   dir, keyed by the file's size+mtime, so the second load is fast. ETC2 is a hardware
   format (8:1 for RGBA, same bytes as BC3), so this restores the memory profile. Needs an
   encoder added as a build-time-at-run dependency (BSD/MIT licensed, e.g. `etc2comp`) —
   a separate milestone of its own, and it must not change pixels enough to break parity
   work (`docs/PARITY.md`).

Also here: `Format::BGRA8_UNorm` (`texture_upload.cpp:29`) → prefer `glTexImage2D` with
`GL_BGRA_EXT`+`UNSIGNED_BYTE` when `GL_EXT_texture_format_BGRA8888` is listed, else swap
channels on the CPU.

### 4.6 Cube maps and the map's own cubemaps

Two paths produce cubes: the `.vtf` faces gathered per mip (`texture_upload.cpp:42-46`) and
the cubemaps OpenBL draws from the map at load (`main.cpp:4760-4780` →
`copy_to_cube_face` + `generate_mips`). Vulkan/D3D and GL disagree about each face's S/T
directions, so:

- Upload-time fix (preferred, one table, all sampling code untouched): per face, flip the
  rows (and swap where the axis tables differ) in `create_texture(cube=true)` and in
  `copy_to_cube_face`.
- Or a shader-side vector permutation — 7 `TextureCube` uses, more invasive.

The face order itself (+X,-X,+Y,-Y,+Z,-Z) is the same in both APIs, so only the contents
move. Accepted by eye: a reflection in wet ground or glass must be upright and un-mirrored,
and the sky's reflections in `sm_pier_1`/`ch_hub_1` compared with the desktop PNG (M3/M4).
**UNVERIFIED** — this one is settled by looking, not by a log.

### 4.7 Alpha-to-coverage and float targets are specialization constants

`PipelineDesc` says a pipeline with `alpha_to_coverage` and `blend == Opaque` and samples > 1
turns the pixel shader's alpha into coverage and sees constant 0 true, and that float
targets are announced by constant 1 (`rhi.hpp:154-157`, built at
`vulkan_device.cpp:1052-1062`; up to 8 lazily built variants per pipeline, `:2340-2362`).
GL has no specialization — but for a non-`vulkan_semantics` target SPIRV-Cross **already
turns each specialization constant into a `#define`**: it emits
`#ifndef SPEC_CONSTANT_<id>` / `#define SPEC_CONSTANT_<id> <default>` / `#endif` and a
`const` alias for it (verified at `spirv_glsl.cpp:3307-3325`, macro named at
`spirv_glsl.cpp:4154-4156` through `constant_value_macro_name`). So the GLES backend keeps the
same variant table and simply prefixes its own `#define SPEC_CONSTANT_0 1` lines onto the
translated source before `glCompileShader` — one translation per shader pair, N cheap GL
compiles per variant. No re-cross-compile, and no `#define` plumbing in the HLSL.

## 5. Shader conversion, construct by construct

Read from `shaders/*` (counts are greps of that directory).

| HLSL in the tree | Count | ESSL 3.x | Note |
|---|---|---|---|
| `Texture2D`, `Texture2D<float>`, `TextureCube` | 57 + 12 + 7 | `sampler2D`, `sampler2D`, `samplerCube` | fine. |
| `SamplerState` separate from the texture | 26 | combined samplers | **VERIFIED** SPIRV-Cross must be told: `build_combined_image_samplers()` (its `README.md:411` says the call is required for desktop GL/GLES targets, and the emitted names come from `to_combined_image_sampler`, `spirv_glsl.cpp:8365`). |
| `[[vk::push_constant]] ConstantBuffer<T>` | every stage file | UBO | `emit_push_constant_as_uniform_buffer` (`spirv_glsl.hpp:120`). |
| `StructuredBuffer<float4\|uint4\|uint>` | 16 + 3 + 1 | `buffer { ... }` SSBO | ES 3.1 (§6). |
| `[[vk::binding(a,b)]]` sets 0 and 1 | all | `layout(binding=…)` | **VERIFIED** SPIRV-Cross only keeps `binding` when `version >= 310` for ES (`spirv_glsl.cpp:2416-2418`) — another reason for 3.1. |
| `nointerpolation` varyings | 7 (`world.hlsl:62,63,69`, `particle.hlsl:30,34`, `particle_soft.hlsl:12`, `footstep.hlsl:25`) | `flat` | fine; `flat in uvec4` is legal ESSL 3.0. |
| `saturate`, `lerp`, `mul`, `frac`, `round`, `discard`, `clip`, `dFdx`-free | 99/66/35/23/9/6/2 | `clamp`, `mix`, `*`, `fract`, `round`, `discard` | done by the HLSL→SPIR-V step already. |
| `GetDimensions(x, y)` | 10 | `textureSize(t, 0)` | SPIRV-Cross handles it. |
| `asfloat` / `asuint` | 50 / 3, in four files: `wet_reflections.hlsl` (22), `rain.hlsl` (16), `imgui.hlsl` (2), `prop.hlsl:259` (1) | `uintBitsToFloat`, `floatBitsToUint`, … | **Fine, and it looked like a trap.** GLSL ES 3.00 has the four bit-reinterpret functions, and SPIRV-Cross emits them for ES targets without any extension: its `bitcast_glsl_op` returns `uintBitsToFloat` for ES (`spirv_glsl.cpp:10585`) and only refuses below ESSL 3.00 (the `is_legacy_es()` branches; `is_legacy_es` = `options.es && options.version < 300`, `spirv_glsl.hpp:987-990`), and its own `#version 310 es` reference output writes `uintBitsToFloat(0x7f800000u)` (`reference/shaders/asm/frag/inf-nan-constant.asm.frag:1,9`). The `asuint(int)` uses in `hash_cell` are same-width integer casts, the trivial branch. Nothing to change in the HLSL. |
| `static const float kSpot[17]` indexed by a computed `uint` (`color.hlsli:39-56`) | 1 | ESSL 3.00 dropped ES 1.00's constant-index rule, so a dynamic index into a local array is allowed | **UNVERIFIED**: M3's compile settles it; if a driver objects the table becomes a `uniform` array or a 16-texel texture. Local to `feeding_light`. |
| Dynamic loops over table lengths (`rain.hlsl:79`, `wet_reflections.hlsl:196`, `world.hlsl`'s style loops) | several | allowed in ESSL 3.0 | watch unroll cost and the `highp` index arithmetic on a phone; they are bounded, so a driver that refuses to unroll is the only risk. |
| `float4x4` in push constants and in tables | `world.hlsl:5`, `skinned.hlsl`, 12 `StructuredBuffer<float4>` files | no row-major qualifier in ESSL | **VERIFIED hazard:** HLSL's default is row-major, so glslang decorates those matrices `RowMajor`, and SPIRV-Cross then wraps every load in a helper — its own comment says the wrapper "may cause significant performance degeneration on some Android devices" (`spirv_glsl.hpp:152-157`, `enable_row_major_load_workaround = true`). Keep it on for correctness in M3, then measure and consider transposing the matrices on the CPU (a `Device`-visible convention, or simply passing them pre-transposed where the shader only ever multiplies `mul(m, v)`). |
| Float precision defaults | — | ESSL has no default float precision in the vertex stage; SPIRV-Cross emits `precision mediump float` per `Options::fragment` (`spirv_glsl.hpp:192-197`) | **must be raised to highp** for this renderer: world coordinates reach ±65,536 Source units and the reversed depth needs the mantissa. Plan: `default_float_precision = Highp`, then mark only what is provably small as mediump. Getting this wrong shows as crawling decals and shimmering lightmaps, i.e. it is exactly the bug the current `main` commit fixed, so it needs its own look. |

## 6. The graphics floor: GLES 3.0 (decided), with 3.1 used when it is there

The user's device is Mali, and the target is **plain GLES 3.0**: a feature may not be relied
on unless ES 3.0 has it. That choice has three concrete consequences, all of them in the
renderer's favour to discover early.

1. **No SSBOs, so `set_shader_data` cannot be a buffer any more.** The interface lets one
   block be 256 KB (`rhi.hpp:132-137`), props need about 150 KB on the biggest map
   (`prop_renderer.cpp:1012-1046`), and ES 3.0's only shader-visible buffer is a uniform
   block, whose guaranteed size is far smaller (the phone reports the real number; Mali is
   typically 64 KB — **UNVERIFIED**). The port therefore puts the per-draw tables in an
   **integer buffer texture**: one `RGBA32UI` texture per frame ring, `texelFetch` instead of
   `style_values[i]`, nearest filtering (no float filtering or `OES_texture_float_linear` is
   needed). `uint4` texels keep float4 and uint4 tables bit-exact (a uint that looks like a
   NaN cannot be canonicalised by a float texture read), and a `uint` table packs four
   elements to a texel. This is Milestone 2.5 below: it touches every shader with a
   `StructuredBuffer` (16 `float4` + 3 `uint4` + 1 `uint` declarations, §5) and the three
   renderers that fill them, behind an HLSL-side `#if` so the Vulkan path keeps the structured
   buffers.
   *Cheaper alternative, if the driver reports 64 KB blocks and the tables can be split by
   stage:* keep uniform blocks and bind slices with `glBindBufferRange`. Rejected for now:
   `world.hlsl` indexes the style table by a computed row (`:141-146`) which no slice
   scheme can express.
2. **Eight fragment texture units is the ES 3.0 guarantee** (`MAX_TEXTURE_IMAGE_UNITS`), and
   the glass variant wants `7 + 4 + 4` = 15 (`world_renderer.cpp:1037, 1055`). Fix: the four
   lamp-shadow maps become **one `GL_TEXTURE_2D_ARRAY`** (`sampler2DArray` is ES 3.0 core),
   and the pipeline that asks for 15 is built against a device-reported unit count. The phone
   usually reports 16, so this is done as a *fallback* that Milestone 3's first compile
   decides (`GL_MAX_TEXTURE_IMAGE_UNITS` is in the M1 log).
3. **ESSL 3.00 output has no `layout(binding=…)`** (SPIRV-Cross drops it below 310,
   `spirv_glsl.cpp:2416-2418`), so the GLES backend binds every sampler, uniform block and
   texture by *location*, which it looks up with `glGetUniformLocation` once per program and
   caches. Same result, slightly more code; the Vulkan path is unaffected.

What ES 3.0 *does* give us, and what the design therefore keeps: instanced drawing, 32-bit
indices, depth textures sampled with `texelFetch`, `texelFetch`-style reads of float
textures, `dFdx`/`dFdy`, MRT (up to 4), sampler objects, `glMapBufferRange`,
`glBlitFramebuffer`, `uintBitsToFloat`, `flat` varyings, output depth from the pixel stage (`gl_FragDepth` is core ✓). Missing and needed: SSBOs (worked around above),
`glMemoryBarrier` (not needed — no compute), `textureGather` (not used — grepped),
atomic counters (not used), `glBufferStorage`/persistent mapping (`EXT_buffer_storage` is a
Mali-common extension; fall back to `glBufferData` streaming, **UNVERIFIED**).

When the log shows GLES 3.1 or 3.2 the same shaders can be cross-compiled a second time with
`version = 310` to get `layout(binding)` and SSBOs back, which is worth doing for speed once
M3 works; the ESSL 3.00 build stays the floor.

## 7. Unofficial Patch mounting: how it works, and what changes on Android

**VERIFIED** reading order — `src/vfs/game_filesystem.hpp:14-31`,
`src/vfs/game_filesystem.cpp`:

- `find_content_dir` accepts either the install root or its `Vampire` folder by looking for
  `pack000.vpk` (`game_filesystem.cpp:96-103`).
- `Folder::read` walks the whole folder with `recursive_directory_iterator`, treats depth-0
  `packNNN.vpk` as archives and everything else as loose files keyed by
  `formats::normalize_game_path` (lower case, `/`) (`:112-130`), mounts packs 000↑ to the
  first gap then 100↑ likewise, highest first, and records packs past a gap in
  `skipped_packs` (`mounted_packs`, `:43-58`; `docs/formats/vpk.md:60-68`).
- Mod folders come from the install root (`install_root / mod`) or as absolute paths, each
  read on its own thread, then layered last-on-top (`:176-195`); `find_mods` recognises a
  folder by `openbl_mod.txt` or by known content folders (`mods.cpp:165, 191-220`) — the
  Unofficial Patch has no manifest, so it goes by its folder name (`mods.hpp:26-28`).
- Only the folder *played* contributes `save/` and `cfg/config.cfg`, and `.vtm`/`.asi`
  plugins and a mod's `dlls/` and `cl_dlls/` are listed as `native_code` and never run
  (`game_filesystem.cpp:193`, `docs/formats/vpk.md:72-82`).
- Mods' `patches/` (`patches/vdata/…`, `patches/python/…`, `patches/dlg/…`) are applied in
  load order by `apply_patches()` (`:190`; `docs/MODS.md:96-236`).
- The game folder itself is found by `--game`, then `gamedir.txt` in the user folder
  (`vfs::read_game_dir`, `mod_list.cpp:133-142`), then `OPENBL_GAME_DIR`, then the program's
  folder and its parent, then the registry/`$HOME` Steam and GOG locations
  (`find_game`, `main.cpp:749-800`; `game_install_candidates`, `desktop.cpp:35-63`).
- `--mod Unofficial_Patch` and the menu's Mods list are the ways to ask for it
  (`docs/MODS.md:11-27`).

**What the patch is, in numbers** (so a phone log can be checked against it): ~16,000 loose
files (`ARCHITECTURE.md:123`), 101 maps of the game's re-made
(`MODS.md:186`), 718 whole files of which 564 can be expressed as patches
(`MODS.md:236`), 735 re-encoded textures whose `.tth` range tables the reader deliberately
does not trust (`docs/formats/textures.md:33`), 577 of its map cubemaps carrying
`resident_mips` 3 with `mip_count` 1, and 27 DXT3 files holding more data than their header
claims — all of that is already handled (`docs/ROADMAP.md:415`).

**What changes on Android (all UNVERIFIED until M2):**

- Paths. `std::filesystem` works on Android, but the app only freely reads
  `/storage/emulated/0/Android/data/<pkg>/files/…` and its own internal dir. Reading a
  normal install layout elsewhere needs either `MANAGE_EXTERNAL_STORAGE` (sideloaded build,
  granted in Settings) or a Storage Access Framework tree pick — and a SAF URI is *not* a
  path, which would mean a new `FileReader` in front of the VFS. Preferred: put
  `Vampire/` and `Unofficial_Patch/` under the app's external files dir with the phone's own
  file manager and give `--game` that absolute path; `gamedir.txt` in the user folder keeps
  the choice between runs (`main.cpp:752-754`). The folder picker
  (`platform::pick_folder`, `desktop.cpp:157-159`) is SDL's native dialog and is **not**
  available on Android, so the first-run question must become an in-app text field or the
  file-based route.
- Case. The VFS canonicalises to lower case, so a filesystem that is case-insensitive or a
  copy that mangled names is survivable; a mod folder renamed `unofficial_patch` still
  mounts (`docs/MODS.md:26`).
- Speed. The recursive walk of 16,000 files took 18.7 s before the fix that stopped asking
  for real paths (`ARCHITECTURE.md:123`); on FUSE/FSDIR-backed shared storage expect worse.
  M2 logs the mount time, and a directory-index cache (the VPK side needs no walk at all, so
  the only cost is the loose files) is the obvious follow-up if it hurts.
- No game files in the repo, ever (`.gitignore` blocks `*.vpk *.bsp *.mdl *.vtx *.vvd
  *.vtf *.tth *.ttz *.lip *.sav`, `LICENSE`/`docs/LEGAL.md`). The APK ships the engine only.

## 8. The rest of the port (not renderer, still in the way)

| Item | Today | Android |
|---|---|---|
| Entry point | `int main(int, char**)` (`main.cpp:19955`), a console program on Windows (`src/app/CMakeLists.txt`) | `android_native_app_glue`/`SDL_main`, so `main(argc, argv)` still runs. Android has no argv: arguments must come from an intent extra or a text file in the user dir. Plan: `args.txt` in the user folder, one argument a line, read before `parse_args` (`main.cpp:14804`'s `--game`/`--map`/`--mod` set works unchanged). |
| Window | `SDL_WINDOW_VULKAN \| RESIZABLE \| HIGH_PIXEL_DENSITY` (`window.cpp:187`) | an Android window is always full-screen; `display_sizes()`/`set_fullscreen()` (`window.cpp:340-380`) become the panel mode list or are bypassed. |
| User folder / log | `SDL_GetPrefPath` (`window.cpp:167-175`); `log.txt` only when there is no terminal, a Windows-only branch (`desktop.cpp:67-90`) | `SDL_GetPrefPath` gives the internal files dir. On Android always log to a file, and also mirror `__android_log_print` so `logcat` shows it. The file must land where the user can reach it without a PC (external files dir). |
| Errors and dialogs | `show_error`, `ask`, `pick_folder`, `pick_file` via SDL (`desktop.cpp:88-159`) | message boxes and `ask` exist on SDL/Android but the file dialogs do not; replace the first-run folder question with an in-app field, and the Mods menu's `Game folder...` button likewise. |
| Input | keyboard + mouse names (`window.hpp:19-118`, `Input::down("w")` etc.), scripts read `scripts/kb_keys.lst` | Milestone 5: SDL3 touch events (fingers) synthesised into the existing `Input` (drag → look, stick → `w/a/s/d`, tap → `use`) plus on-screen buttons. The whole game already talks to `Input` by *name*, so the mapping layer is small and the scripts and bindings keep working. |
| Threads | `core::JobPool` (`src/core/jobs.cpp`), a separate render thread (`src/app/render_thread.cpp`, `OPENBL_RENDER_THREAD=0` disables it), `std::async` per mod folder | Fine on Android, with two rules: the EGL context is current on the render thread only, and nothing calls into the device off that thread (which is why `record_parallel` is not overridden, and why §3's upload path keeps GL object creation on the render thread or behind the device mutex). If EGL/SDL prove unhappy with a context being made current on a thread other than the window's, `OPENBL_RENDER_THREAD=0` is the fallback (it is already supported). |
| Python 2.1 | CPython 2.1.3 built from source with `cmake/python21/config.h` (`docs/ARCHITECTURE.md` decision 3, `cmake/Python21.cmake`); a POSIX branch already exists (`config.h:79-105`), and `stackcheck.c:15` covers `__linux__` via `pthread_getattr_np` | Android *is* `__linux__`, so it should compile; bionic differences (no `ftime`, `pid_t`, `struct tm::tm_zone`) need a look. **UNVERIFIED, and it is a risk**: `game::Session` always creates a `PythonHost` (`session.cpp:49`), so even `--map` needs the interpreter. Fallback: build the viewer against a stub host that reports "scripts unavailable" for M2-M4, then bring Python up for M5. |
| FFmpeg, audio | FFmpeg (Bink movies) via pkg-config off Windows (`cmake/Dependencies.cmake:42-64`); SDL audio (`mixer.cpp:45-90`) | `-DOPENBL_WITH_FFMPEG=OFF` for the first builds (the intro movies then do not play; `src/media` is not built, `src/CMakeLists.txt:12-14`). SDL audio works on Android; 5.1/4.0 speaker probing (`mixer.cpp:79-85`) falls back to stereo. |
| ImGui | only for the mod editor (`src/editor/CMakeLists.txt`) | out of scope: `VTMBModEditor` is not built for Android. |
| Build | CMake ≥ 3.25, Ninja, C++20, 64-bit enforced (`CMakeLists.txt:15-17`) | `arm64-v8a` satisfies the 64-bit check. NDK r26+ with `-DCMAKE_TOOLCHAIN_FILE=…/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_shared`, exceptions on (the code throws everywhere, `rhi.hpp` and the formats use `FormatError`). |
| **Cross-building the shaders** | `$<TARGET_FILE:glslang-standalone>` is *executed* at build time (`cmake/Shaders.cmake:17`) | **VERIFIED blocker.** Under the Android toolchain that target is an arm64 binary; the runner cannot execute it. Fix: build the tool for the *host* (a separate `ExternalProject`/`FetchContent` sub-build with the native toolchain, or download a pinned prebuilt `glslangValidator` + `spirv-cross` in CI) and use it for both the desktop and the Android configure. This lands in Milestone 1's build, before any phone code. |
| CI | no `.github/workflows` in this repository today (`ls .github` — none) | add one: job 1 host tools + Linux/Vulkan build + `ctest` (the desktop guard); job 2 NDK arm64 + ESSL shader step + Gradle assemble of the APK as an artifact. Milestone 1 is "the first green APK artifact". |

## 9. Milestones, each one answerable from the phone

Rules held throughout: one milestone at a time and a stop for approval; the desktop
Windows/Linux Vulkan build stays green (it is the reference image for every comparison,
`docs/PARITY.md`); no game files in the repository; and **after two failed builds on the
same problem, stop and report** rather than guess.

| # | Milestone | What is implemented | What you do on the phone | What proves it |
|---|---|---|---|---|
| **1** | **The APK opens, clears the screen, writes a log file.** | The Android NDK build (arm64, GLES-only `openbl_rhi` with `OPENBL_RHI_VULKAN=OFF` so glslang, volk and VMA are not needed at all), an APK shell (Gradle + SDL3's own Java, copied from the fetched SDL source so nothing third-party is vendored), a `VTMBProbe` shared-library target that opens a window through `platform::Window`, makes a **GLES 3.0** context, clears to the frame's clear colour for 240 frames, writes every capability to `log.txt`, and exits. Plus the Vulkan-1.1 extension probe (§1.1). | Install the APK from the Actions artifact, open it, wait 5 s, send `log.txt`. | One log file with: device/SoC/Android/API level; `GL_VERSION`, `GL_VENDOR`, `GL_RENDERER`, the **whole** `GL_EXTENSIONS` list; `MAX_TEXTURE_SIZE`, `MAX_[COMBINED_]TEXTURE_IMAGE_UNITS`, `MAX_VERTEX_TEXTURE_IMAGE_UNITS`, `MAX_VERTEX_ATTRIBS`, `MAX_SAMPLES`, `MAX_UNIFORM_BLOCK_SIZE`, `MAX_ARRAY_TEXTURE_LAYERS`, `MAX_DRAW_BUFFERS`, `MAX_RENDERBUFFER_SIZE`, `MAX_3D/ARRAY_TEXTURE_SIZE`; whether `EXT_color_buffer_float`/`_half_float`, `OES_texture_float_linear`, `EXT_texture_format_BGRA8888`, `EXT_texture_compression_s3tc`/`_etc`/ASTC, `EXT_texture_filter_anisotropic`, `EXT_clip_control`, `OES_vertex_array_object`, `EXT_buffer_storage` are present; the EGL config chosen and the surface size; "cleared 240 frames in X ms" (so a frame time on the phone); and the Vulkan probe's device name, API version and extension list with `VK_KHR_dynamic_rendering`, `VK_KHR_synchronization2`, `VK_KHR_swapchain` and `textureCompressionBC` flagged yes/no. The screen must be the uniform `FrameDesc::clear_color` (0.05, 0.05, 0.07), so "it draws" is visible and not a guess.
| **2** | **Finds the game folder and lists what it mounts.** | `--game`/`args.txt`/`gamedir.txt` on Android, `GameFileSystem` mounted from shared storage, `--mod Unofficial_Patch`, the log of archives, loose files, `skipped_packs`, `native_code`, patches applied, and `vfs` lookups. No drawing. | Copy `Vampire/` + `Unofficial_Patch/` into the app's folder with the phone's file manager, write the path into `gamedir.txt` (or type it in the app), start it, send `log.txt`. | Counts that can be checked against the desktop: **15 archives** — pack000-pack010 and pack100-pack103, of which pack010 is the directory index and pack100/pack102 are the 9-byte empties (`docs/formats/vpk.md:39-45`), **5,312 loose files** under `Vampire/` (`formats/vpk.md:50`), `Unofficial_Patch` recognised with no manifest and named by its folder (`mods.hpp:26-28`), its ~16,000 loose files found (`ARCHITECTURE.md:123`), `fs which`-style answers showing the patch's copy winning for e.g. `maps/sp_tutorial_1.bsp` and `python/vamputil.py` (its saves are loaded over the patched maps: `docs/formats/saves.md:63`), and 0 `skipped_packs`. Also: mount time and the milliseconds to read one `.bsp` — the storage-performance number everything later depends on. |
| **2.5** | **The per-draw tables move off buffers and onto a texture, on the desktop Vulkan build.** | §6's consequence 1, done on the path that works today: `CommandList::set_shader_data` grows a GLES-mode backend that fills a `GL_RGBA32UI` texture, and the shaders read it through one `#if` in a new `shaders/shader_data.hlsli` (structured buffer on Vulkan, `texelFetch` on GLES). Renderers unchanged. This lands *before* any drawing on the phone, and is checked by re-rendering the parity PNGs on Windows/Linux. | Nothing on the phone yet; this is the milestone that protects the desktop. | The same screenshots as before the change, pixel for pixel, and `openbl-cli`'s tests green in CI.
| **3** | **One textured map with lightmaps.** | The world pass on GLES: textures (RGBA8 from BC), samplers, pipelines, bind groups, push constants as UBOs, SSBO shader data, render targets, depth-as-texture, capture; the shader translation of `world.hlsl` + `color.hlsli`; `--map … --screenshot`. Extras off: props, characters, sky, water, AO, shafts, bloom, tone mapping, envmaps. | Start with `sp_tutorial_1` or `sm_apartment_1` at a fixed `--pos`/`--angles`, take a screenshot, send the PNG and the log. | The PNG matches the desktop Vulkan render of the *same* camera (you know what it should look like): right way up, walls not culled, lightmaps aligned to the geometry, no crawling when the view turns (which is the reversed-depth and highp-precision test, §4.3/§5). Log: draw calls, triangles, textures uploaded and their bytes, ms per stage, frame time. |
| **4** | **Props, NPCs and sky.** | `prop_renderer`, `detail_prop_renderer`, `character_renderer` (skinning; `--no-cloth` is fine to start), sprites, decals, static-prop fades, the sky box, then envmaps/cubemaps (`copy_to_cube_face` + `generate_mips`, §4.6) and light styles. Still keyboard/`--walk` only, no touch. | Same fixed cameras plus a couple of `--shots` lists; a short `--sequence N --fps F` run, and one map with the sky visible (`sm_pier_1`, `ch_hub_1`). | NPCs posed and animating, grass and pebbles outdoors, the sky not mirrored, a wet street or glass showing a reflection that is upright and on the right side, decals solid (`bp_chase_1`'s 141 of them, per `main`'s commit message). Memory: log texture bytes, SSBO ring use and RSS here, because this is where a phone runs out. |
| **5** | **Touch: looking around and walking.** | The input layer: fingers → `Input` names, a left-half virtual stick for `w/a/s/d`, right-half drag for the view, tap-to-use, on-screen buttons for jump/crouch/discipline/use, Escape via the back gesture, and the frame-rate pacing. | Play: start a new character or load into the tutorial, walk, look, open a door, talk. | A log with the frame-time distribution (median, 95th) and one `--screenshot` per area you visit; the real acceptance is "I can play the tutorial". If the menu has to come first (no keyboard), that is a Milestone 5a item — say the word and I will pull it in. |

Out of these five, deliberately: sound (it works on SDL already; a `--record-audio` run can
be checked later), FFmpeg/Bink movies, the mod editor, the water/rain/glass/AO/shaft passes
(each is a flag today, and each is a candidate for a "mobile quality" preset), and parity
work against the original.

## 10. What Milestone 1's log still has to decide

Answered by the user already: the GPU family (Mali), the floor (plain GLES 3.0 → §6, which
adds Milestone 2.5 because the per-draw tables cannot be SSBOs), and how the install is reached
(all-files access → §7).

Still open, and each one is a line in the M1 log:

1. Are there 16 fragment texture units, or 8? Below 16, the four lamp shadow maps become one
   `GL_TEXTURE_2D_ARRAY` (§6 consequence 2).
2. Does the driver take BC natively (`GL_EXT_texture_compression_s3tc` — unlikely on Mali),
   and is `GL_EXT_texture_format_BGRA8888` there (§4.5)?
3. `GL_EXT_color_buffer_float`: is the tone-mapping path possible at all, or does the window
   format carry every pass (§3)?
4. `MAX_TEXTURE_SIZE` ≥ 4096 — the lightmap atlas is 2048 or 4096 wide and half-float
   (`world_renderer.cpp:1932, 2009`); below 4096 the atlas has to be split.
5. `MAX_SAMPLES`, and whether a depth blit resolves at all (§4.4).
6. `GL_EXT_clip_control`: with it, reversed depth and the y-flip come free; without it the
   viewport-space fix has to be built by hand (§4.3).
7. `MAX_UNIFORM_BLOCK_SIZE` — how small the push-constant replacement has to be (§3).
8. Are `VK_KHR_dynamic_rendering` + `VK_KHR_synchronization2` present *and* are the BC
   formats supported (§1.1)? Both extensions make a Vulkan 1.1 device usable; BC is
   optional (without it DXT decodes to RGBA8). On the M1 log: no extensions, no BC — the
   stock driver is GLES-only, an imported PanVK driver is the Vulkan route (§1.2).
9. `GL_OES_vertex_array_object` / `EXT_buffer_storage` / ASTC: which conveniences exist.

## 11. Milestone 1 as built: what is there, and how it was checked

Written 2026-12-27, on the branch, before the first APK was run on the phone.

| File | What it is | How it was checked |
|---|---|---|
| `src/probe/main.cpp` | The bring-up program: log tee, device and driver facts, a window, frames, a PNG, the file-system survey. | **VERIFIED** built and run on Linux (`-DOPENBL_BUILD_PROBE=ON`): it printed `probe: FAILED: SDL_CreateWindow failed: OpenGL support is either not configured in SDL or not available in current SDL video driver (dummy) or platform` and exited 1, having written that line to both log files. A run that fails is worth a lot here — the first version segfaulted instead, and the reason (the display survey ran before `SDL_Init`, and the log's file buffers were destroyed before the failure line was written) is fixed and re-run. |
| `src/probe/vulkan_probe.cpp` | §1.1's answer: instance version, device extensions, BC/ETC2/ASTC format support, and a real `vkCreateDevice` with the two 1.3 extensions. | **VERIFIED** to compile against `Vulkan-Headers vulkan-sdk-1.4.363.0` (the tag the project pins) with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow`. Not yet run: no Vulkan loader in this sandbox. |
| `src/rhi/opengl/gles_device.cpp` | The backend's skeleton: a context, the driver's whole account of itself, a cleared frame, a present, a readback; every other method throws by name. | **VERIFIED** to compile against the Khronos `GLES3/gl3.h` (ES 3.0) the same way, with the same warnings on. `GL_MAX_UNIFORM_COMPONENTS` turned out not to exist in ES 3.0 — the check found it. |
| `src/rhi/include/openbl/rhi/opengl.hpp` | `create_gles_device(Window&, GlesOptions)`, beside `vulkan.hpp`'s `create_vulkan_device`. | **VERIFIED** named the same way, so §4.2's selection is a call-site change. |
| `src/platform/window.cpp`, `window.hpp` | `WindowDesc::api` picks `SDL_WINDOW_OPENGL` or `SDL_WINDOW_VULKAN`; `platform::GlesContext` (SDL owns EGL, the config and the surface). | **VERIFIED** to compile against SDL `release-3.4.18` headers. The API names came from that source, not from memory: `SDL_GL_CreateContext`, `SDL_GL_SetSwapInterval`, `SDL_GetWindowSizeInPixels`, `SDL_GetAndroidExternalStoragePath`, `SDL_GetAndroidSDKVersion`, `SDL_HINT_ANDROID_TRAP_BACK_BUTTON`. |
| `src/rhi/CMakeLists.txt` | `OPENBL_RHI_VULKAN` / `OPENBL_RHI_OPENGL`, one `openbl_rhi` target either way. | **VERIFIED** with both configurations in this sandbox (see below). |
| `cmake/Dependencies.cmake`, `src/CMakeLists.txt`, `CMakeLists.txt`, `src/probe/CMakeLists.txt` | The probe's build, and FFmpeg off on Android. | **VERIFIED** by configuring and building `openbl_probe` here: 320 tasks, **zero** of them glslang, volk, VMA, imgui or CPython — the probe's link line does not reach them, which is what makes Milestone 1 cheap. |
| `android/` + `.github/workflows/android.yml` | The APK shell and the build. | **UNVERIFIED** until CI runs: no NDK, no Android SDK, no Gradle and no Java compiler exist in this sandbox (`dl.google.com` and `services.gradle.org` are not reachable from it). The versions the workflow pins are read from the runner image's own manifest (CMake 3.31.6, Ninja, NDK 27.3.13750724, JDK 17 default, Gradle 9.9.3 — hence the pinned Gradle 8.11.1 and AGP 8.7.3 pair). |

### Things this found out, that the plan above assumed or did not know

1. **`-DOPENBL_BUILD_GAME=OFF` does not work today.** `README.md:37` says it "builds only the
   format libraries and the CLI", but `openbl_game` (always built, `src/CMakeLists.txt:9`) links
   `openbl::audio` (`src/game/CMakeLists.txt`), which only exists when `OPENBL_BUILD_GAME` is ON
   (`src/CMakeLists.txt:13-15`); `openbl-cli` also links `openbl::platform`
   (`tools/openbl-cli/CMakeLists.txt:2`), which is likewise inside that guard. **VERIFIED** by
   reading those four files; CMake would fail at generate time. So the Android build turns the
   game on and builds one target of it, instead of trying to make the off case work; fixing the
   claim is a separate change and is not in this milestone.
2. **CPython 2.1.3 is downloaded at configure time**, whatever is going to be built
   (`cmake/Python21.cmake:8-12` runs `FetchContent_MakeAvailable` when the file is included
   from `CMakeLists.txt:56`). **VERIFIED.** It costs a CI step nothing (the archive is small and
   the objects are only built if a target needs them), but it means *every* configure needs
   `www.python.org` reachable, and the cross-compile risk of §8 arrives with the milestone that
   builds `VTMBRemastered`, not before it.
3. **SDL3's own Android Java cannot be used unchanged with a static SDL.** Its
   `SDLActivity.getLibraries()` returns `{"SDL3", "main"}` (**VERIFIED**,
   `android-project/app/src/main/java/org/libsdl/app/SDLActivity.java:295-305` of the pinned
   tag) while `SDL_SHARED` is OFF in `cmake/Dependencies.cmake:99-100`, so there is no
   `libSDL3.so` to load; `android/VTMBProbeActivity.java` overrides it, and also shows where
   `getArguments()` would supply the `--map` style arguments of §8 without a terminal.
4. **SDL's CMake refuses to build on a Linux box with no X11 or Wayland headers** unless
   `-DSDL_UNIX_CONSOLE_BUILD=ON` (**VERIFIED**, `cmake/macros.cmake:412-416`). The desktop job
   passes it; an Android build is exempt, since the same line excludes `ANDROID`.
5. The device's `info()` reports `backend = "gles"` and `adapter = GL_RENDERER`, which is the
   line `main.cpp:14866` already prints as `renderer: <backend> on <adapter>` — so the day the
   game itself builds, "which backend is this" needs no new code to answer.

## 12. The first CI runs: what a build machine tells you when you cannot read its log

Milestone 1 has been built by GitHub Actions four times, on 2026-12-27, and all four were red.
Neither is *evidence about the phone* — nothing has run on a device yet — so what follows is
about the harness, and it is why the harness looks the way it does now.

**Reading a failure without the log host.** (The first three attempts were red and their reason was not knowable at all; the numbers below are that fourth run's.) `gh run view --log` asks
`results-receiver.actions.githubusercontent.com`, which this workspace cannot reach (only
`github.com`, `codeload`, `api.github.com`, `npmjs`, `pypi` can). What *is* reachable is
`GET /repos/{owner}/{repo}/check-runs/{id}/annotations`, and every `::error::` a step echoes
becomes an annotation. So `android/report-failure.py` turns the last lines of a failed job's own `ci.log` — and every
line that names a failure, wherever it sits — into annotations, in the log's own order, and a
future build can be read from here. **VERIFIED**
that annotations arrive: the runs above reported `Process completed with exit code 1` and, for
the reporting step itself, `exit code 4`.

**What the harness has learned so far.** `probe-apk` died at CMake's *generate* step (§12.1,
fixed in the commit that adds this section); `desktop` died compiling a file Milestone 1 does not
touch (§12.1, unresolved). That is the honest state of Milestone 1: code complete, self-checked
where a check was possible (§11), and not yet proven by a machine that compiles for `aarch64`.

**Four facts about the runner that were not knowable from the plan.**

1. It has three NDKs (`27.3.13750724`, `29.0.14206865`, `30.0.16248370`), and the environment
   variable pointing at them is in flux — `ANDROID_NDK_HOME` is being retired in favour of
   `ANDROID_NDK_LATEST_HOME`, which names the *newest*. `android/build.sh` now prefers the
   release SDL's own `android-project` asks for (r28), because being compiled by a beta clang
   is not a property this port needs.
2. Its Gradle is 9.9.3, which the pinned Android Gradle Plugin 8.7.3 does not accept, so the
   workflow installs Gradle 8.11.1 and `app/build.gradle` takes its `ndkVersion` from
   `-POPENBL_NDK_VERSION` rather than guessing one — otherwise Gradle picks a different NDK than
   the one that produced the `.so` and complains about missing ABIs.
3. A Gradle project with no `settings.gradle` repositories block cannot resolve the Android
   plugin at all: it is published on Google's maven, not on the plugin portal (§11's first
   attempt). Fixed in `android/settings.gradle`.
4. The workflow's own token was refused when posting a comment on its commit (exit 4 is how
   `gh` answers an HTTP error), even with `permissions: contents: write`; the attempt stays as a
   second channel and `|| echo`s, so a refusal cannot hide the annotations.

**What is still needed from a human, either way:** the text of a red step, which is openable on
the phone at `Actions` → the run → the red job → the red step → *scroll to the bottom*. One
screenshot of those last thirty lines answers more than another ten builds.

### 12.1 What the annotations said, and the one bug that came out of it

The fourth run reported through the annotations, which is the first time this port has had a
machine's own words about a failure:

```text
CMake Error at cmake/Shaders.cmake:14 (add_custom_command):
  Error evaluating generator expression:
    $<TARGET_FILE:glslang-standalone>
  No target "glslang-standalone"
Call Stack (most recent call first):
  src/editor/CMakeLists.txt:18 (openbl_add_shader)
CMake Generate step failed.  Build files cannot be regenerated correctly.
```
**VERIFIED** (run 52067775537, job `probe-apk`, 2026-12-27).

The cause is structural, not a typo: `cmake/Shaders.cmake` compiles HLSL by running a glslang
that *the same build produces and consumes*, which is a host tool. A native build has one; an
Android cross-build does not — glslang's own project leaves its `StandAlone` front end out of
that configuration, so the generator expression names nothing and CMake refuses to generate.
This had been invisible until now because the plan's first Android configure had never been run
by a real cross toolchain (§11's checks were made with the desktop one).

The fix is in `cmake/Shaders.cmake`: when there is no `glslang-standalone` and
`CMAKE_CROSSCOMPILING` is set, `openbl_add_shader` returns without generating anything, and a
native build without the target still fails with a message that names the function. That is
correct for Milestone 1 rather than a way around it — the only shader `openbl::rhi` asks for is
the Vulkan backend's output-gamma pass (`src/rhi/CMakeLists.txt:24`, inside `if(OPENBL_RHI_VULKAN)`),
and the GLES backend compiles no shader yet (§6). A source file that later includes a header
that was not generated fails to compile, which is where that truth belongs. A host glslang is on
the list for the milestone that needs it: §5's SPIR-V → SPIRV-Cross → ESSL route needs a
compiler that runs on the build machine anyway.

**One report from the same run that is not explained.** The desktop job's annotations carried

```text
src/formats/vdata.cpp:713:38: error: 'add_equip_flags' was not declared in this scope
src/formats/vdata.cpp:713:56: error: 'struct openbl::formats::ExcludedEquipment' has no member named 'required'
```
while `g++ -std=c++20 -fsyntax-only -I src/formats/include -I src/core/include
src/formats/vdata.cpp` on this workspace's tree, at the commit CI checked out, exits 0 —
`add_equip_flags` is declared at `vdata.hpp:237` and `ExcludedEquipment::required` is a member at
`vdata.hpp:426`, and neither is inside a preprocessor conditional (the header has none). So the
two machines saw different `vdata.hpp` under the same SHA, which is not a thing that should
happen, and it is unresolved. Nothing in Milestone 1 touches `src/formats`. The desktop job is
`continue-on-error` for exactly this reason: until its own baseline is known, a red cross there
says nothing about the Android work. The next run's annotations will carry the compiler's fuller
message, which should settle it.

### 12.2 The fifth run: the configure is right, the compile is not

With `openbl_add_shader` staying quiet in a cross-build, the Android job's *configure and generate*
steps pass (**VERIFIED**, run 52069277915: the step `Configure (CMake, arm64, GLES backend only)`
is green, and `Build libopenbl_probe.so` is the one that is red). The build reaches
`[262/324]` — the dependencies and most of `openbl_formats` compile for `aarch64` — and then:

```text
FAILED: [code=1] src/formats/CMakeFiles/openbl_formats.dir/ain.cpp.o
```
so one file of the format library fails under the NDK's clang 18 where g++ here does not
(`g++ -std=c++20 -Wall -Wextra -fsyntax-only src/formats/ain.cpp` exits 0, **VERIFIED** here).
Which sentence clang objects to is not yet known: the run's report carried the `FAILED:` line and
the compiler's command, but not the diagnostic itself, because ninja writes the reason four lines
below the line that says a command failed and the reporter only looked one line either side. That
is now fixed (`android/report-failure.py` gives a `FAILED:` block eight lines of room, tested
against a log of exactly this shape), and the workflow prints the block in full before publishing
it, so the next run names the line and the reason.

Also from that run, for the record: `android/build.sh`'s NDK preference resolved to
`/usr/local/lib/android/sdk/ndk/27.3.13750724` (the image has no r28; r27 is the one SDL's own
`android-project` was written against). SDL's `Could NOT find LibUSB`, `Could NOT find OpenGL` and
`Package 'gbm' ... not found` lines are that project's normal feature probe and not failures —
they appear in a green configure, and reading them as errors is what an annotation list tempts
you to do.

### 12.3 The first real porting bug: libc++ has no `std::from_chars` for floats

The sixth run's report named it, which is what the annotations are for:

```text
src/formats/ain.cpp:111:28: error: call to deleted function 'from_chars'
```
**VERIFIED** (run 52069670200, `FAILED: src/formats/.../ain.cpp.o`, NDK r27's clang). The line
reads one of a node's three origin coordinates out of an `"x,y,z"` token, and `origin` is a
`std::array<float, 3>` — so this is the first place the fork asked the C++ standard for something
the library on the other side of the phone does not have, and it arrived with no hint from any
build on this machine, where libstdc++ has had the function since GCC 11.

The reason is in libc++'s own headers, not in this repository: `include/charconv` pulls in
`__charconv/from_chars_integral.h`, `to_chars_integral.h` and `to_chars_floating_point.h`, and
there is **no** `from_chars_floating_point.h` to include — the declarations the library does emit
for the floating-point types are deleted ones (**VERIFIED** against the sources tagged
`llvmorg-18.1.8` and `llvmorg-19.1.0`, fetched from the upstream repository on 2026-12-27). NDK
r28, r29 and r30 will say the same until upstream writes it.

`openbl::formats::from_chars` (`src/formats/include/openbl/formats/from_chars.hpp`,
`src/formats/from_chars.cpp`) is therefore the name this project uses where it reads a number out
of text: on libc++ it forwards the float case to a decimal scanner plus `strtof_l` of a `C`
numeric locale, and on every other library it is `std::from_chars`, unchanged, so **a desktop
build's numbers cannot have moved** — one `#if` decides it, and nothing else in the file runs
there. Eight files of `src/formats` changed call name; nothing else about them did.

What the portable path promises is the standard's contract, and `tests/test_from_chars.cpp`
checks it the only way it can be checked from here: it runs the portable function and
`std::from_chars` over the same table of strings — `"1,2,3"`, `".5"`, `"+1"`, `" 1"`, `"1e"`,
`"0x1p3"`, `"inf"`, `"NaN"`, `"1e-45"`, `"1e40"`, thirty-odd more — and requires the same
`errc`, the same end pointer, and the same **bits** (so `-0` stays negative). **254 assertions
pass** (**VERIFIED**, run on this workspace with the file's own doctest build, 2026-12-27). Two
of those cases are the ones a first guess got wrong, and they are worth keeping in mind for every
other text parser this port will touch:

1. the standard's *floating-point* `from_chars` reads `"inf"` and `"nan"` (its form is `strtod`'s,
   unlike the integer one), and
2. `strtof` sets `ERANGE` for a **subnormal** result, which the standard does not call a range
   error — so a range error counts only when the value left the type, past its largest or rounded
   down to nothing.

Locale is not decoration: the game embeds a Python interpreter (`src/script`), and an interpreter
that calls `setlocale` would otherwise decide what a map's decimal point is. Hence
`newlocale(LC_ALL_MASK, "C", …)` once, and `strtof_l`.

### 12.4 The APK exists: run 52070408449 is green for `probe-apk`

With the `from_chars` change in, the Android job passed end to end —
`Configure (CMake, arm64, GLES backend only)`, `Build libopenbl_probe.so`,
`Pack the APK (Gradle)` and the artifact upload all **success** (**VERIFIED** from
`GET /repos/…/actions/runs/52070408449/jobs`, whose steps are listed by name and status;
commit `1546bc4`, 2026-12-27). The APK it produced is **3,297,213 bytes, of which `lib/arm64-v8a/libopenbl_probe.so` is
3,225,120** — both numbers published by the job's own `::notice::` annotation on the next run,
which reads the finished APK with `unzip -l` rather than trusting that the copy worked (the
artifact zip that Actions stores is 1,322,554 bytes, which is the same file compressed).

Two things follow, and neither is a claim about the phone.

**What is proven:** the toolchain in `android/build.sh` builds the engine's `openbl::formats`,
`openbl::core`, `openbl::platform`, `openbl::rhi` (GLES backend, no Vulkan) and `openbl_probe`
for `aarch64-none-linux-android26` with NDK r27's clang; Gradle with AGP 8.7.3 packs the result
into an installable APK; and the whole thing takes about three minutes on a free runner. The
desktop job is still red, on a file this milestone does not touch (§12.1).

**What is not:** that the APK opens, that the GL context is made, that the screen clears to the
configured colour, and what the driver has to say about itself. Milestone 1 is **not accepted
until `log.txt` comes off the phone**, because every one of its acceptance criteria is a line in
that file (§9).

The APK is on a rolling pre-release so that a phone can fetch it from a link rather than an
artifact zip: `https://github.com/Stlucifer15t/VTMBRemaster/releases/download/android-probe/app-debug.apk`
(**VERIFIED**: the step ran on run 52070869010, and `GET /repos/…/releases/tags/android-probe`
answers with the asset `app-debug.apk`, 3,297,213 bytes, updated 2026-12-27T06:49Z). The tag never
moves, so the same address is always the newest build. To install it: open the
link in Chrome, allow "install from this source" once when asked, open VTMBProbe, wait about
fifteen seconds so the log flushes, then send
`Android/data/org.openbl.probe/files/VTMBProbe/log.txt` — reachable in the Files app under
Internal storage → Android → data, and the file is also listed in the log's own first lines
because the program prints where it wrote.

## 13. Milestone 2 as built: finding the game folder and listing what it mounts

`src/probe/mount_probe.cpp` (linked into the same `VTMBProbe` APK) does §9's Milestone 2 with
**no window and no drawing** when it finds a game folder:

- **Where the folder comes from**, in order: `--game` (argv on a desktop, or `args.txt`),
  `gamedir.txt`, `OPENBL_GAME_DIR`, then a `Vampire/` folder found inside one of the config
  folders. The config folders are `platform::user_data_dir()` (the internal files dir),
  the app's external files dir (`SDL_GetAndroidExternalStoragePath()`),
  `/storage/emulated/0/Download/VTMBProbe` (where the log goes), `/storage/emulated/0/Download`
  and `/storage/emulated/0`. `args.txt` is one argument a line (§8): `--game`, `--mod`,
  `--user-dir` are read.
- **Mods**: `--mod NAME` as on the desktop; with none asked for, the probe mounts
  `Unofficial_Patch` if it is beside the game, so the phone test only needs `gamedir.txt` (or
  a `Vampire/` folder in the app's folder).
- **The log** (`log.txt`, same three output folders as M1): content dir, mount time in ms,
  every archive with entry count, directory-index mark and file size; loose-file counts for
  the game folder and each mod (`GameFileSystem::game_stats()` / `mod_stats()`); mod identity
  (manifest yes/no); played folder; total files and shadowed count; `skipped_packs`;
  `native_code`; patched files/maps, patch problems and conflicts; `fs which` answers for
  `maps/sp_tutorial_1.bsp` and `python/vamputil.py`; the ms to `read_map` one `.bsp`
  (`maps/sp_tutorial_1.bsp`, or the first map found) and the bytes; and `read` of
  `python/vamputil.py`.
- **No game folder found**: the log says where it looked and the probe falls back to the
  Milestone 1 screen clear, so an APK installed without game files still produces the M1 log.
- **Folder picker** (`android/app/src/main/java/org/openbl/probe/VTMBProbeActivity.java`):
  before the native probe starts, an `AlertDialog` directory browser lists the folders under
  `/storage/emulated/0` (starting at the saved `gamedir.txt` folder or `Download/`). **Select
  this folder** checks for `pack000.vpk` there or in `Vampire/`, writes `gamedir.txt` into the
  app's files folder (where `platform::user_data_dir()` reads it) and starts the probe;
  **Cancel** starts it without changing `gamedir.txt`. If all-files access is not granted
  (API 30+), a first dialog offers the Settings screen for it. The picker is Java because
  SDL3's Android file dialog does not implement the open-folder type (verified in SDL
  3.4.18's `src/dialog/android/SDL_androiddialog.c`). Both dialogs use an explicit
  `Theme_DeviceDefault_Light_Dialog_Alert`: with the app's `Theme.NoTitleBar.Fullscreen`
  the folder list came up white on white until a row was tapped (the phone's report).

**VERIFIED** here: `mount_probe.cpp`, `game_filesystem.cpp` and `probe/main.cpp` pass
`clang++ -std=c++20 -fsyntax-only` against the tree's headers and SDL 3.4.18 headers.

**VERIFIED on the phone** (TECNO CK6, 2026-12-27, log after the folder picker chose
`/storage/emulated/0/Download/VTMB-apkvision-English`): the mount ran and logged. That
install is a repack, not the retail layout the §9 row's numbers come from, so its counts
differ as expected: **18 archives** (`pack000`-`pack013` plus `pack100`-`pack103`; `pack011`
is the directory index, `pack100` is 9 bytes), **246 loose files** under `Vampire/`,
`Unofficial_Patch` recognised with **no manifest** and **29,054 loose files**, played folder
`Unofficial_Patch`, 80,830 files all told (22,397 shadowed), **0 skipped_packs**, one
`native_code` (`Bin/loader/vtmb-tweaks.vtm`), 0 patch files/maps (this patch copy has no
`patches/`), `which maps/sp_tutorial_1.bsp` and `which python/vamputil.py` both **loose under
`Unofficial_Patch`** (the patch wins), and `read_map maps/sp_tutorial_1.bsp` gave 19,267,723
bytes in **39.0 ms**; the mount itself took **3450.5 ms**. `probe: OK`. The folder picker's
first build was white-on-white until a row was tapped; the explicit light dialog theme above
is the fix, awaiting the next phone install.

## 14. Milestone 2.5 as built: per-draw tables in an RGBA32UI texture

`shaders/shader_data.hlsli` is the one place the per-draw tables are declared. A shader
writes `SHADER_DATA_F4(name);` / `SHADER_DATA_U4(name);` / `SHADER_DATA_U(name);` and reads
element `i` with `SD_F4(name, i)` / `SD_U4(name, i)` / `SD_U(name, i)`. Two branches:

- **Default (Vulkan):** `[[vk::binding(0, 1)]] StructuredBuffer<...>` — exactly what the
  shaders had before, so the desktop path is unchanged.
- **`-DOPENBL_SHADER_DATA_TEXTURE=1` (GLES mode):** `Texture2D<uint4>` at set 1 binding 0
  read with `Load` (`texelFetch`), plus a 16-byte uniform block at binding 1
  (`ShaderDataBlock { uint base; }`) giving the block's first texel. One texel is 16 bytes;
  a `uint` table packs four elements per texel. `uint4` texels keep `float4`/`uint4` tables
  bit-exact (a uint that looks like a NaN cannot be canonicalised by a float texture read).

All 20 shaders that had a `StructuredBuffer` were converted (including `glass.hlsl` and
`particle_soft.hlsl`, which inherit the declaration from `world.hlsl` / `particle.hlsl`);
the renderers are unchanged. `cmake/Shaders.cmake` passes the define to glslang when
`OPENBL_SHADER_DATA_TEXTURE` is ON and depends on the new header.

The Vulkan backend implements the texture path under the same define so the configuration
can be built and compared on the desktop: one `RGBA32UI` image per shader-data chunk (1024
texels a row, 16 KB rows), the staging buffer copied with `vkCmdCopyBufferToImage`, the
`ShaderDataBlock` in a dynamic uniform buffer, and a copy→shader barrier. The option is
`OPENBL_SHADER_DATA_TEXTURE` in `src/rhi/CMakeLists.txt`.

**VERIFIED in CI** (run 52130929882, 2026-12-27): the `desktop` job is green again — the
default build (Vulkan, structured buffers) and the new
`Configure and build the texture shader-data configuration` step (`openbl_rhi` +
`openbl_render` with `-DOPENBL_SHADER_DATA_TEXTURE=ON`, shaders compiled with the texture
branch) both succeed. Two pre-existing desktop blockers were fixed on the way: CPython 2.1's
`getargs.c` needs `VA_LIST_IS_ARRAY` on x86-64 Linux (`cmake/python21/config.h`), and
`tools/openbl-cli/main.cpp` was missing `<cstring>` for `std::memcpy`.

**Not yet verified:** a pixel-for-pixel comparison of the texture path against the default
Vulkan render (the phone is the first GLES target; the desktop Vulkan texture path is built
but not yet run against the parity PNGs). The GLES backend itself is Milestone 3.

## 15. Milestone 3 as built: shader translation, the GLES backend, the game APK

**VERIFIED in CI** (run 52260782993, 2026-12-28): the `game-apk` job built
`libopenbl_vtmb.so` and packed `game-debug.apk` (14.2 MB), published on the rolling
`android-game` release; the probe APK and the desktop guard are green on the same commit.
**First phone run:** the APK starts and reaches pipeline creation, then reports
`gles: program link failed` — ESSL 3.00 has no `layout(location)` on varyings and the
stages, translated separately, name them differently. Shaders are now translated to
**ESSL 3.10** for every pipeline (the phone is GLES 3.2; a 3.0-only device gets a clear
"needs GLES 3.1" error from pipeline creation instead). After that the app ran with a
black screen: the render thread (src/app/render_thread.cpp) issued GL calls on a thread
without the EGL context, which lives on the main thread; on Android the render thread is
now off unless `OPENBL_RENDER_THREAD=1`. The Android log is also copied to
`Download/VTMBRemastered/log.txt`, which a phone's file manager can open.

**Second phone run (2026-12-28):** the game launches, loads the main menu and the demo level
script, then fails to link a pipeline: `The number of fragment samplers (17) is greater than
the maximum number allowed (16)`. Cause: HLSL helpers in `color.hlsli`/`world.hlsl` took
`Texture2D`/`TextureCube`/`SamplerState` parameters; glslang compiled each as a separate
SPIR-V image/sampler parameter and SPIRV-Cross emitted a separate combined sampler uniform
named `param...` for each (no texture unit of its own, and counted against GLES's 16
fragment sampler limit). Fix: `shaders/envmap.hlsli` uses the declared globals directly, and
`world.hlsl`'s `lamp_blocked` selects its lamp map by index instead of taking a texture
parameter; `cmake/EmbedShader.cmake` also merges an image's dummy combined sampler
(`Load`/`texelFetch`) into its real sampler when the shader has both (the lightmap in
`glass.hlsl`, whose 17 uniforms become 16). All 72 shaders were checked with the pinned
glslang/SPIRV-Cross: no `param` samplers remain and the largest shader has 16.

**Landscape.** Both activities (`android/app` and `android/game`) declare
`android:screenOrientation="sensorLandscape"`. SDL treats the window as resizable and
overrides that manifest value with `FULL_USER` unless given an explicit orientation hint.
`src/platform/window.cpp` therefore sets `SDL_HINT_ORIENTATIONS` to
`LandscapeLeft LandscapeRight` before `SDL_Init` on Android, so SDL's later Java orientation
request stays in landscape after the folder picker closes and the game window is created.
The Android window also requests `SDL_WINDOW_FULLSCREEN`, which tells SDL's activity to hide
system bars and use the display cutout area instead of leaving the status-bar inset around
the game.
GLES push-constant UBOs transpose the leading row-major HLSL matrix before upload because
the renderers provide those matrices in GLM's column-major representation.

**Universal signing key and automatic versions.** One OpenBL release key signs both APKs.
The keystore is never in the repository: CI decodes it from the repository secrets
`ANDROID_KEYSTORE_BASE64` into `$RUNNER_TEMP/openbl-release.p12` and passes
`OPENBL_KEYSTORE_PASSWORD`, `OPENBL_KEY_ALIAS`, `OPENBL_KEY_PASSWORD` as environment
variables to Gradle (`android/common.gradle`); locally a copy lives outside the repo in
`~/.config/openbl/` and `android/build.sh` picks it up. Without it Gradle falls back to its
per-machine debug key. APKs built before this change were signed with the CI runner's
ephemeral debug key, so the first APK signed with the universal key must be installed after
uninstalling the old app once; every APK after that installs over the previous one.
`android/build.gradle` uses the full Git revision count as `versionCode` and
`0.1.<versionCode>` as `versionName`; both are compact and advance with committed
changes. CI checks out full history so local and CI builds of the same commit agree.
The first APK with this smaller code needs a clean reinstall because Android rejects
version downgrades; later APKs install as updates. CI prints `apksigner verify --print-certs` and
`aapt2 dump badging` for each APK.

- **Shader translation.** `openbl_add_shader` (`cmake/Shaders.cmake`) compiles each HLSL entry
  point to SPIR-V with glslang as before, then (with `OPENBL_RHI_OPENGL`) runs SPIRV-Cross
  with `--es --version 300 --fixup-clipspace --glsl-emit-push-constant-as-ubo
  --combined-samplers-inherit-bindings` and `--reflect`. `cmake/EmbedShader.cmake` joins
  the SPIR-V array, the ESSL source (fragment default precision raised to `highp`), the
  image-name → texture-unit table (from the reflection JSON) and a `ShaderCode` constant in
  one header. Renderers use `<symbol>_code` instead of `<symbol>`; `rhi::ShaderCode` gained
  `glsl_es` and `glsl_es_images`.
- **Host tools for cross-builds.** An Android configure cannot execute the arm64 glslang or
  SPIRV-Cross, so `cmake/Dependencies.cmake` fetches their sources and adds an
  `ExternalProject` (`cmake/host-tools`) that builds host copies from the same pinned tags;
  the shader rules run those.
- **The GLES backend** (`src/rhi/opengl/gles_device.cpp`) implements the whole `rhi::Device`
  and `CommandList` surface: buffers, textures (BGRA upload when the extension exists, CPU
  swap otherwise; BC only when `GL_EXT_texture_compression_s3tc` is listed), samplers,
  render targets (FBO + depth texture or renderbuffer, MSAA renderbuffers with resolve,
  `RGBA16_Float` when `GL_EXT_color_buffer_float`), pipelines (ESSL compiled at pipeline
  creation; alpha-to-coverage and float-target variants are extra fragment compiles with
  `#define SPIRV_CROSS_CONSTANT_ID_*`; uniform blocks bound by name — shader data block at
  1, push constants at 0; combined samplers assigned the texture unit of their image),
  bind groups, scissor, indexed draws, render targets, depth clear, cube-face copies and
  mip generation. Per-draw shader data goes to a `GL_RGBA32UI` texture (1024 texels a row)
  plus a small uniform block ring; push constants go to a dynamic uniform-buffer ring.
  Frames are drawn into an offscreen FBO whose row 0 is the scene's top (no
  `--flip-vert-y`: `gl_FragCoord`/`SV_Position` and the top-left scissor then match
  Vulkan's), and `end_frame` flips the image once when blitting to the panel. The output
  gamma pass uses the same `gamma.hlsl` pipeline. Winding is swapped for the Y-flipped
  projection, and the front face is inverted accordingly.
- **App integration.** `main.cpp` reads `args.txt` (one argument per line) on Android,
  defaults to `--backend gles` there (`--backend vulkan` overrides), includes SDL's
  `SDL_main.h` on Android, and the app builds as `libopenbl_vtmb.so`; `src/app/CMakeLists.txt`
  skips the mod editor on Android. Shaders translate to ESSL 3.10 (`cmake/TranslateShader.cmake`;
  `ShaderCode::glsl_es_version` records it), which gives layout(location) on varyings and
  textureGather for the shadow pass; the GLES backend checks for GLES 3.1 at pipeline creation. `platform::log_without_terminal` tees stdout/stderr to
  `log.txt` (external app files folder, then internal) and logcat. The Android module
  `android/game` (`org.openbl.game`) shows the same folder picker as the probe when no
  `gamedir.txt` exists, then starts the native game; `android/build.sh` gained
  `game-configure`, `game-native`, `game-apk` and `game-all`, and `.github/workflows/android.yml`
  gained a `game-apk` job publishing to the rolling `android-game` release.
- **Verified locally:** all shaders used by `world.hlsl` and `gamma.hlsl` translate and embed;
  the generated header compiles; `gles_device.cpp` passes a syntax/warning check against the
  Khronos GLES 3 headers. **Unverified:** the Android cross-compile and first phone run
  (CPython 2.1 on bionic and the game code's Android paths are the next things CI will tell).

## 16. The menu close and the black screen, as the fourth phone run left them

**Phone run 4** (2026-12-29, APK of run 52601650150, commit `607889b3`): the game reaches
the main menu, draws a first frame whose offscreen readback has the menu in it
(`nonblack=2043616/2592000`), presents and swaps successfully — and the screen stays
black; a few seconds later the app closes by itself, with no sound heard.

**The close, explained by the log.** Frame 2's raw dt was **4.75 s** (`menu: draw
time=4.75439`): the first frame's music decode (`music: playing music/Vampire_Theme.mp3`)
and present happened inside it. `menu_clock += dt` took all of it (the scene clock caps at
0.1 s a frame; the menu clock did not), so the menu's particle systems advanced 4.75 s at
once, spawned ~2000 quads, and the draw became hundreds of one-quad groups (each a
`set_shader_data` of `glTexSubImage2D` + UBO updates). The log then ends mid-draw with **no
`CRASH signal=` line**, so the process was killed from outside — an ANR or a watchdog — not
signalled. The crash logger's own `module_base=0x0` also says its `/proc/self/maps` parse
found nothing, so even a signalled crash would have logged useless offsets.

Fixes (commit `63f47293`): the menu clock takes at most 0.1 s a frame, as the scene clock
does; the crash logger finds the module base with `dladdr` on its own code (then
`dl_iterate_phdr`, then the maps); a `frame: dt=...` line logs any raw dt over 0.5 s.

**The black screen, narrowed.** The offscreen frame has the menu; the same shader-present
path works on a pbuffer probe of this driver; the swap reports success. What has never been
observed is the **window surface itself** with the new path (the one full-surface readback
of the blit path returned zeros and was dropped for disturbing the driver). The next build
probes five pixels of FB0 **before the swap** on the first frame and asks EGL for the
surface's own size (the context was made at 2264x1026, the first frame drew at 2400x1080):
non-zero probes with a black screen mean the draw landed and the problem is the surface's
compositing; zeros mean it never reached FB0.

**The sound.** The mixer reports a device and the music decoded, but nothing proved either.
The log now carries the device's format, the decoded clip's length and peak sample, and a
heartbeat every 30 s of mixed audio from the device's callback.

## 17. Reduced resolution, invisible FPS and the theatre cutscene (2026-12-30)

The supplied `cc6f5b10e9ce4007/log.txt` has three appended launches. The first two
start at **800x363**, becoming **800x360** after the surface settles; the last
starts at **1200x544** and contains only menu work. The GLES resolution choice
does size the offscreen frame. In the two theatre runs, 159 logged main-view
samples have a median **434.63 ms** (range 354.71–1958.33 ms). Resolution alone
has not solved the cutscene slowdown.

**Measurement correction:** `Profile::Lap` measures CPU wall time, not GPU
timestamps. A long `draw: main view` can include scene preparation, driver
submission and synchronization. Calling the previous log proof of a fill-rate
bottleneck was not justified. The next build adds `view CPU:` scopes for
visibility, opaque world/props/characters, shadows, ropes/detail props and
translucency, plus bounded `gles: CPU call timings` summaries for uploads,
pipeline/texture/vertex changes and draws. Slow-frame summaries include actual
frame size, samples, largest auxiliary target, upload bytes/rows, triangle count
and push-ring wraps. No GPU waits or synchronous queries are added. These are
CPU timings, including any driver blocking, not GPU execution timings.

**Two FPS submission defects (code verified):** `text(..., y=8)` uses a baseline,
not a top edge, so larger glyphs can be clipped; requesting a missing `Default`
scheme font draws nothing. Also, the game only added FPS when `ui_later` was
already true; cinematics can omit the HUD entirely. The diagnostic now uses
font-independent red bitmap glyphs on a dark panel, sized relative to the frame
height, drawn even without a HUD and unaffected by HUD opacity. Its rate is
measured from raw wall-clock intervals, not the simulation's smoothed `dt`.

**Clock defect (reproduced in a standalone test):** outlier resets cleared the
sample count but not the circular write index. During refill, `mean()` read the
first four entries even when the new samples were written elsewhere. Feeding a
76.5 s load followed by 0.43 s frames reproduced a false 19.4475 s step every
fifth frame, matching the repeated ~19 s steps in the log. Resetting the write
index fixes the recurring stale-history steps. This does not account for the
separately measured render cost. Tests cover resets at every ring offset and
the overlay's colour, bounds, size and opacity restoration at three frame sizes.

Phone visual verification and the detailed render breakdown remain pending.
No game APK was launched during this investigation; the original log and game
assets were not modified.
