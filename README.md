# Pulse Benchmark

A portable, offline Windows 10 and 11 x64 benchmark written in C++ with Win32, Direct3D 11 and DirectX 12.

![Orbit, the DirectX 12 benchmark, showing a glowing sphere and three rings reflected in a tiled floor](docs/orbit.png)

## Get started

1. Open the [latest release](https://github.com/nano11b/pulse-benchmark/releases/latest) and follow the Windows download link in the release notes, or build from source. The builds are unsigned.
2. Open **Pulse-3.0.exe**. Close background workloads, check the selected storage folder and keep your power settings consistent.
3. Run **Quick** for a single sample or **Extended** for the median of three samples.
4. Open **Results** to inspect and export the measurements. Use **Scores** to compare against a reference.

## Tests and reports

| View | What it measures |
| --- | --- |
| Overview | Single-thread and multi-thread CPU performance, integer throughput, GPU compute, memory bandwidth and latency, and sequential and random storage I/O |
| Monitor | System CPU and RAM use, plus process I/O over the last minute |
| History | The last 20 completed runs on this PC |
| 3D test | Orbit at 1080p, 1440p or 4K, with average FPS, 1% low FPS and per-frame timing |
| Stress | CPU calculation checks, memory pattern verification, sampled GPU output checks, or all three together |
| Scores | Per-test, component and overall indices relative to a measured reference |

**Reference scores.** A reference scores 1,000. Use **History → Set as reference** or import a suite CSV exported from **Results** on another PC. Use the same reference and run profile for both machines. A lower memory latency earns more points. Each component is weighted equally in the overall index, which requires all 12 tests. No population rankings are inferred.

**Stress testing.** Stay present and press Escape to stop. Automatic temperature cutoffs require compatible CPU or GPU readings from a running Libre Hardware Monitor WMI provider. If readings are missing, monitor temperatures independently. Passing a test cannot rule out hardware faults.

**Storage and privacy.** Storage tests write a temporary file of 128 MiB or 512 MiB per pass. History and references stay under `%LOCALAPPDATA%\PulseBench`. Exported reports may include timestamps, device names and drive letters.

## Build

Install [Zig 0.13.0](https://ziglang.org/download/#release-0.13.0) on your PATH. From the checkout in Windows Command Prompt, run

```bat
build.cmd
```

This creates `Pulse-3.0.exe`. A Linux host with Zig 0.13.0 can cross-compile the same Windows target with

```sh
tail -n 1 build.cmd | tr -d '\r' | sh
```

For sensor setup, benchmark methodology and interpretation, see the [user guide](README.txt).

## Validation

The Windows builds have been exercised under Wine with software graphics. Physical GPU behavior and live temperature readings still need verification on a Windows PC. The stress cutoff logic was checked with simulated readings.
