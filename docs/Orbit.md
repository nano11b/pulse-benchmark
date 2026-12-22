# Orbit / Eclipse

![A measured Eclipse frame rendered at 960 × 540 with Balanced quality under Wine and Mesa software Vulkan](orbit-eclipse.png)

Eclipse is a Direct3D 12 graphics test with a fixed 15-second camera path. Its result stands alone. Compare **the same scene revision, resolution, quality, presentation mode and display conditions**. Older Orbit versions rendered a different scene. Neither a 3.x Orbit result nor a Direct3D 11 compute measurement is interchangeable with Eclipse.

## Workload and controls

Select a DXGI adapter, a render resolution and a quality preset. The renderer accepts 320–7,680 pixels across and 240–4,320 vertically. Preview scaling leaves the render target unchanged. Borderless fullscreen uses the monitor containing the main window. Match its aspect ratio to avoid stretching. Press Esc in the scene or close the scene to cancel. The current submitted frame may need to drain. Driver calls, compilation and pipeline creation can also delay cancellation.

The pixel shader traces a rotating sculpture of beveled metal rings, two moving satellites and a luminous core. A fixed-seed 128 × 128 texture supplies bilinear samples for atmospheric noise, stars and core modulation. The shader evaluates approximate occlusion, animated key lighting, Fresnel highlights, floor reflections, a filmic tone curve and gamma. A second raster pass uses instanced, additive quads. The scene emphasizes pixel shading with some vertex processing and blending. It does not measure peak triangle throughput or use dedicated ray-tracing hardware.

| Preset | Primary steps, maximum | Reflection steps, maximum | Floor shadow steps, maximum | Samples per pixel | Glints |
| --- | ---: | ---: | ---: | ---: | ---: |
| Performance | 48 | Sky only | Off | 1 | 256 |
| Balanced | 72 | 42 | 12 | 1 | 1,024 |
| Ultra | 96 | 70 | 12 | 2 | 4,096 |

## Timing, method Eclipse 1

- Compilation, device setup and initial resource allocation precede warm-up. The first warm-up frame uploads the texture. After at least one second of warm-up, the camera and capture clocks restart together. The first measured frame samples the path at time zero. Subsequent frames use actual elapsed time at the previous completion. Systems follow the same path at different sampling densities.
- **End-to-end frame time** uses the Windows performance counter between consecutive frame completions. It includes window messages, CPU command recording, queue submission, presentation, timestamp resolves when available, fence wait and device checks. Pulse uses a two-buffer flip-discard swap chain with Present(0, 0) and waits for the queue fence before starting the next frame. This limits frames in flight. Compositing, presentation throttling, other work and display routing can affect the results. These are application frame times, not measured display scan-out times.
- **CPU submission** is the mean elapsed wall time from getting the back buffer and resetting commands through return from ExecuteCommandLists. It excludes Present and fence waiting.
- **GPU execution** is the mean of pairs of queue timestamps bracketing the render-target transition and two draws. Each difference is divided by the queue frequency and converted to milliseconds. Pulse resolves each pair into a distinct readback offset and maps the data once after capture. Unavailable queries, readback failure or any nonpositive interval suppress the metric. CPU and GPU work can overlap. Do not sum these intervals.
- **Memory** is the selected adapter's DXGI process-local segment usage for node 0 at the end, in MiB. This snapshot includes other local allocations by Pulse. Integrated graphics can use system memory. Missing or zero readings are unavailable.
- Capture ends with the first complete frame at or after 15 seconds. It retains all measured durations, including stalls. A cancelled, interrupted or failed capture has no valid FPS result. A full timeline of 65,536 frames before 15 seconds also invalidates the run. Increase resolution or quality and repeat.

## Reading the results

Average FPS is the number of measured frames divided by their total elapsed seconds. Mean frame time is total milliseconds divided by frame count. P50, P95, P99 and P99.9 are nearest-rank percentiles on sorted durations, using one-based index `ceil(N × percentile / 100)`. Peak is the longest frame. The graph preserves capture order. Lower frame times indicate faster delivery.

1% low FPS is 1,000 divided by the arithmetic mean duration in milliseconds of the slowest `ceil(N / 100)` frames. 0.1% low uses `ceil(N / 1000)`. The former needs at least 100 frames and the latter, like P99.9, needs at least 1,000. A stutter is a frame strictly longer than both twice the median and 1/30 second. This heuristic counts individual frames, including adjacent ones.

## Validation and recovery

A D3D12 device at feature level 11_0 or higher, DXGI flip-model support and the Windows D3DCompiler 47 library are required. A missing dependency, invalid target, allocation failure, nonstandard presentation status, removed device or GPU fence timeout can prevent completion. Keep the window visible. If rendering fails, check graphics drivers and device selection, then reduce resolution or quality. Avoid comparing results across remote sessions or software renderers.

From the repository root, the host test needs no graphics device.

```sh
g++ -std=c++17 tests/orbit_stats.cpp -o orbit_stats
./orbit_stats
```

The Windows harness defaults to checking invalid parameters, unavailable graphics and pre-cancellation without rendering.

```bat
zig c++ -target x86_64-windows-gnu -std=c++17 -fno-rtti -fno-exceptions -nostdlib++ -O2 -s -Wall tests/orbit_windows.cpp Scene.cpp -o orbit_windows.exe -lgdi32 -luser32 -ldxgi -luuid
orbit_windows.exe
```

For an intentional graphics test, `orbit_windows.exe --cancel` posts Escape after the borderless preview opens. `orbit_windows.exe --render 0` performs a 960 × 540 Balanced capture on adapter 0. Use 1 for Performance or 2 for Ultra. These tests exercise the renderer without benchmarking unrelated system components.

The embedded screenshot came from the renderer harness under Wine and software Vulkan. Native Windows validation should repeat all three presets, verify adapter routing on hybrid systems, exercise monitor scaling and device loss, and compare CPU/GPU timing boundaries against a graphics profiler. A software-rendered smoke test cannot establish hardware accuracy.

## Frame export

The on-screen result retains the settings of the completed capture even when the next run is configured differently. Changing the adapter or restarting the scene can clear the result. Use **Export CSV** before leaving or rerunning. Choose a new file name. The export contains the scene revision, width, height, quality, fullscreen flag, one-based frame index, frame duration and cumulative elapsed milliseconds. It omits machine identifiers. The graph groups adjacent frames by column when the display is narrower than the timeline and preserves each column's maximum. The CSV always includes every frame.
