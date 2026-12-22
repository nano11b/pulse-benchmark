# Pulse Benchmark 4.0

**Windows 10 and 11 x64 · portable release candidate**  
Measure CPU, graphics, memory and storage, then compare results against your own hardware. Pulse uses native C++, Win32 and DirectX. The suite works offline without an account or administrator privileges.

![Pulse dashboard under Wine](docs/dashboard.png)

## First run

1. Launch **Pulse-4.0.exe**. Check the detected hardware in **Dashboard → All details**. Choose a GPU and a writable local test folder.
2. Open **Benchmarks**. Select Quick for a trial or Standard for three samples. Review the estimated writes before starting. Deselect Storage to avoid the disk workload.
3. Choose **Start benchmark**. Press Esc to cancel. Select a measurement in **Results** to inspect individual samples, then **Set reference** to save a named local baseline.
4. Compare the same workloads before and after a change. A reference scores 1,000. A dash indicates missing or incompatible data. No global rankings are inferred.

![Actual three-pass CPU-only run under Wine](docs/results.png)

## What's new since 3.3

- Resizable ten-page interface with themes, keyboard controls and a hardware inventory.
- Independently versioned method 4, synchronized workers, configurable sample windows, verified storage and GPU work, and variability flags.
- Orbit / Eclipse with DirectX 12 timestamps, frame percentiles, stutter detection and configurable rendering.
- Per-processor activity, optional sensors, verification counters, configurable stress duty cycle and explicit thermal coverage warnings.
- Session history, optional local storage, legacy migration, named comparisons, anonymized reports and an offline CLI.

![Orbit / Eclipse rendered under Wine with software Vulkan](docs/orbit-eclipse.png)

## Documentation

[Windows guide](README.txt) · [Build and packaging](docs/Build.md) · [Command line](docs/CLI.md) · [Workloads](docs/Workloads.md) · [Scoring](docs/Scoring.md) · [Orbit](docs/Orbit.md) · [Hardware and safety](docs/Hardware.md) · [Local files](docs/Library.md) · [Reports](docs/Reports.md) · [Validation and limitations](docs/Validation.md)

Windows builds use Zig 0.13 and Go. Run `build.cmd` on Windows or `sh scripts/build-windows.sh` on Linux. The GUI embeds the preview, icon, manifest and optional service helper. The executable is unsigned. Check the supplied SHA-256 file before use.

**Privacy** · New installations keep results in memory unless you enable saving or explicitly create a file or reference. Existing Cloudflare consent carries over. See the guide before enabling local history. The [Debian app](linux/README.md) remains on 3.3. The [Cloudflare service](cloud/README.md) is unchanged.

Screenshots show Wine and software graphics. The hardware strings and measured values illustrate the interface and are unsuitable as hardware references.
