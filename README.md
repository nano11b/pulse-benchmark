# Pulse Benchmark

Pulse 3.2 benchmarks Windows 10/11 x64 and Debian amd64. Both ports use the same native CPU and memory workloads. Graphics use DirectX on Windows and OpenGL on Debian. Local benchmarks do not require a connection.

**New in 3.2** — GPU selection, read-only SMART diagnostics, regression warnings, PDF reports, private history sync and opt-in community comparisons. [Download Pulse 3.2](https://pulse-benchmark.labspool.workers.dev/) for Windows and Debian. The public Cloudflare service provides signed updates. Private sync and leaderboards require a member token.

- [Debian installation, CLI and build instructions](linux/README.md)
- [Windows user guide](README.txt)
- [Optional Cloudflare setup and update signing](cloud/README.md)

![Orbit, the DirectX 12 benchmark, showing a glowing sphere and three rings reflected in a tiled floor](docs/orbit.png)

## Get started

1. Build from source or use the appropriate package. The Windows executable and Debian package are unsigned.
2. Open **Pulse-3.2.exe** on Windows or **pulse-benchmark** on Debian. Close background workloads, check the selected storage folder and keep your power settings consistent.
3. Run **Quick** for a single sample or **Extended** for the median of three samples.
4. Open **Results** to inspect and export the measurements. Use **Scores** on Windows or **History** on Debian to compare against a reference.

## Using 3.2

- **System** lets you choose a GPU for the next compute, 3D and stress runs. Windows cycles through hardware adapters. Debian lists devices exposed by EGL. The choice lasts for the session.
- **System → SMART health** reads available drive status, temperatures, power-on hours, NVMe endurance and error counters, or common ATA attributes. Install smartmontools 7+ separately and ensure your user has device access. Pulse neither changes drive settings nor elevates privileges. SMART status cannot predict every failure.
- **Results → Save PDF** writes a one-page suite report with hardware descriptions, a timestamp, pass readings and medians. The built-in PDF fonts replace non-ASCII characters with question marks.
- **Results** highlights a possible regression when throughput falls by at least 10% or memory latency rises by at least 10% against the median of the last three to five comparable results for that test. Comparisons match CPU and profile, plus GPU for compute or volume for storage. Debian also matches RAM size and worker count. Repeat under similar power and temperature conditions before drawing conclusions.
- **History → Sync history** asks before sending saved run summaries to your configured service. Downloaded summaries stay separate from local scoring references. Use the optional command-line helper to share a single test or view a members-only leaderboard. See the [cloud guide](cloud/README.md) for setup and privacy details.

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

This creates `Pulse-3.2.exe`. A Linux host with Zig 0.13.0 can cross-compile the same Windows target with

```sh
tail -n 1 build.cmd | tr -d '\r' | sh
```

For PDF, SMART and sync, build the [Go helper](cloud/README.md#build-the-helper) and put `pulse-cloud.exe` next to `Pulse-3.2.exe`. Both files are in the portable ZIP.

For sensor setup, benchmark methodology and interpretation, see the [user guide](README.txt).

## Validation

The Debian runner and desktop have been exercised on Debian 13 with Mesa software rendering. The Windows builds have been exercised under Wine with software graphics. Physical GPU behavior and live temperature readings still need verification on a Windows PC. The stress cutoff logic was checked with simulated readings.
