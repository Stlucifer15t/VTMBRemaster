# Mobile GPU pass diagnostics

The GLES backend retains its existing whole-frame elapsed query and can also
sample timestamp checkpoints when `GL_EXT_disjoint_timer_query` supports
`GL_TIMESTAMP_EXT` (a positive timestamp counter bit count).

Every 300 frames, at most 96 checkpoints are recorded. Only one sample is in
flight. Results are checked at least three frames later and read only when the
last checkpoint is available. Unsupported timestamp queries are ignored; Vulkan
and other command-list implementations keep their existing behaviour.

Example output:

```text
gles: gpu pass frame=1200 label=view opaque geometry and sky elapsed_ms=12.4
```

Each line measures the interval **since the preceding checkpoint**, not a nested
inclusive scope. Labels repeat for water, monitor and main-camera views in draw
order. Resolve labels include pending work after the last mark. The frame tail
includes final compositing and output presentation commands, not the CPU swap
wait. A sample that exceeds the fixed checkpoint capacity is truncated.

GPU timestamps can include idle time when CPU submission cannot keep up, and
driver instrumentation may affect a sampled frame. Do not sum CPU phase times
with GPU times or treat a single sample as proof of shader cost. Compare repeated
samples with the ten-second FPS and p50/p95/p99 wall-time summaries, at the same
map position, camera, resolution and effective visual settings. The preset label
alone does not prove that all its individual options are still enabled.

Disjoint samples (for example, during a GPU clock discontinuity) are discarded.
The whole-frame and checkpoint timers share a disjoint epoch so one timer cannot
clear the flag and accidentally make the other's invalid sample appear valid.

These diagnostics do not lower resolution, alter presets, or change simulation
or input routing. They are intended to select a separately testable rendering
optimization, not to establish an FPS improvement on their own.

## Comparing Asylum save loads

Use the same quicksave, keep the camera still for 30 seconds after loading,
and compare the three `performance: map=sm_asylum_1` and `frame pacing:`
windows. Check `options: video` for the shadow setting (0 off, 1 simple,
2 complex, 3 soft). Separate the first frame's resource creation from steady
play. In the older logs, only slow frames had `CPU call timings`; these
samples cannot establish an average for the whole run.

The GLES log now includes a sample every 61 frames to cover both shader
buffers and avoid always coinciding with the 60-frame GPU timer. Within
`shader_upload`, `shader_map` measures mapping, copying and unmapping,
`shader_subdata` measures synchronized fallback writes, and `shader_view`
measures texture view setup. Each is milliseconds/count. A busy bank can
use the fallback for the entire frame. Compare `shadow_receiver_triangles`
with total `triangles` to separate extra geometry from upload overhead.
Shadow receiver draws also upload shader data, so their CPU timings overlap.

## Santa Monica after the GLES load fix

The phone log after `61552ce2` reaches both Asylum and Santa Monica with
`swap=ok end_gl=ok`, with no new GL error. Santa Monica gameplay windows are
roughly 9–14 FPS at 1200×540. Whole-frame GPU intervals in busy views are about
67–99 ms; these can include CPU starvation, not just GPU shader execution.
Translucent submission accounts for roughly 13–19 ms of CPU time in these views.

`translucent sample ms:` now splits submission between world, props,
characters, sprites and particles once per 61 translucent passes. It neither
waits for the GPU nor changes rendering. `translucent CPU: collect and sort`
separates collection from submission. These samples are not FPS improvements.
Ambient particle sorting avoids square roots when all depth offsets are zero;
emitters with offsets retain the original distance-minus-offset comparison.
