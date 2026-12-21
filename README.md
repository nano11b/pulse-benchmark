# Pulse Benchmark

Pulse 3.1 benchmarks Windows 10/11 x64 and Debian amd64. Both ports use the same native CPU and memory workloads. Graphics use DirectX on Windows and OpenGL on Debian. Local benchmarks do not require a connection.

**New in 3.1** — a Debian GTK desktop, a headless Linux runner, three-pass spread indicators and an optional Cloudflare service for signed updates and private reports.

- [Debian installation, CLI and build instructions](linux/README.md)
- [Windows user guide](README.txt)
- [Optional Cloudflare setup and update signing](cloud/README.md)

![Orbit, the DirectX 12 benchmark, showing a glowing sphere and three rings reflected in a tiled floor](docs/orbit.png)

## Get started

1. Build from source or use the appropriate package. The Windows executable and Debian package are unsigned.
2. Open **Pulse-3.1.exe** on Windows or **pulse-benchmark** on Debian. Close background workloads, check the selected storage folder and keep your power settings consistent.
3. Run **Quick** for a single sample or **Extended** for the median of three samples.
4. Open **Results** to inspect and export the measurements. Use **Scores** on Windows or **History** on Debian to compare against a reference.

## Tests and reports

| View | What it measures |
| --- | --- |
| Overview | Single-thread and multi-thread CPU performance, integer throughput, GPU compute, memory bandwidth and latency, and sequential and random storage I/O |
| Monitor / System | Live CPU and RAM usage, plus process I/O history on Windows |
| History | The last 20 completed runs on this PC |
| 3D test / Orbit | Orbit at 1080p, 1440p or 4K, with average FPS, 1% low FPS and per-frame timing |
| Stress | CPU calculation checks, memory pattern verification, sampled GPU output checks, or all three together |
| Scores | Per-test, component and overall indices relative to a measured reference |

**Reference scores.** A reference scores 1,000. Use **History → Set as reference** on Windows or **Results → Use as reference** on Debian, or import a suite CSV exported from **Results** on another PC. Use the same reference, operating system, graphics API and run profile for both machines. A lower memory latency earns more points. Each component is weighted equally in the overall index, which requires all 12 tests. No population rankings are inferred.

**Stress testing.** Stay present and press Escape to stop. Temperature cutoffs require compatible Linux hwmon readings or Libre Hardware Monitor WMI readings on Windows. If readings are missing, monitor temperatures independently. Passing a test cannot rule out hardware faults.

**Storage and privacy.** Storage tests write a temporary file of 128 MiB or 512 MiB per pass. History and references stay under `%LOCALAPPDATA%\PulseBench` on Windows or `$XDG_STATE_HOME/pulse-benchmark` on Debian. Exported reports may include timestamps, device names and drive letters.

## Build on Debian

With Go 1.23+, g++, libepoxy-dev, make, dpkg-dev and the GTK dependencies installed, run `make test deb`. The package includes the cloud helper. Use `make` and `linux/pulse.py` to run from a checkout without Go.

## Build for Windows

Install [Zig 0.13.0](https://ziglang.org/download/#release-0.13.0) on your PATH. From the checkout in Windows Command Prompt, run

```bat
build.cmd
```

This creates `Pulse-3.1.exe`. A Linux host with Zig 0.13.0 can cross-compile the same Windows target with

```sh
tail -n 1 build.cmd | tr -d '\r' | sh
```

For sensor setup, benchmark methodology and interpretation, see the [user guide](README.txt).

## Validation

The Debian runner and desktop have been exercised on Debian 13 with Mesa software rendering. The Windows builds have been exercised under Wine with software graphics. Physical GPU behavior and live temperature readings still need verification on a Windows PC. The stress cutoff logic was checked with simulated readings.
