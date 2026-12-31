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
