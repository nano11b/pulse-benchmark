Pulse 3.1  |  Windows 10/11 x64

Open the portable executable. It is unsigned. No browser, installation, extra
runtime or administrator access is required. To build, install Zig 0.13.0 on
PATH and run build.cmd in this folder. Code uses Win32 and Direct3D directly.

Select test cards, select Quick or Extended, then run the benchmark.
Tab and Space also work. Escape requests cancellation after the current batch.
Results shows passes and medians. Export CSV writes the most recent run.
Close other workloads and use the same power mode, version and settings for
comparisons. Scores are relative to your chosen reference.

Quick takes one 1-second compute sample. Extended uses three 2-second samples.
CPU measures double-precision Mandelbrot iterations using one worker or up to
64 logical processors. Integer mix counts dependent xorshift32 updates on
the same multi-worker configuration. CPU and memory use warm-up batches.
GPU measures 64-round float4 shader throughput, including synchronization,
using the first non-software DXGI adapter and Direct3D 11 feature level 11.
Memory uses 64 MiB blocks, single-threaded. Copy counts bytes once. Latency
uses a randomized chain of dependent loads, one per cache line. Caches matter.
Lower latency is better. All other metrics favor higher results.

Choose a writable folder on the desired local volume. Each storage pass writes
and reads an exclusive file (128 MiB Quick, 512 MiB Extended) in 4 MiB blocks
and performs 128 or 512 random 4 KiB reads and writes at queue depth one.
The file uses unbuffered write-through I/O and delete-on-close. Allow at least
32 MiB extra free. Avoid repeated runs on flash storage with limited endurance.
Hardware caches, sync overhead and filesystem behavior affect measurements.

Unavailable can indicate driver, allocation, space or filesystem constraints.
An interrupted run can have fewer samples. Results are for comparison and
cannot diagnose hardware failure. CPU and GPU names come from the OS.

Monitor samples system CPU and RAM plus process I/O roughly once per second.
These are Windows counters, not temperature or power sensors. Graphs keep
one minute in memory. Process I/O includes cached data and non-disk devices.
History compares each completed run with its immediate predecessor. It stores
up to 20 records (timestamp, profile, CPU, GPU, drive letter, medians) in
%LOCALAPPDATA%\PulseBench\runs21.dat. To reset, close Pulse and delete this
file. Compare under the same conditions. Missing scores appear as dashes.

Orbit  /  DirectX 12
Open 3D test, choose 1920x1080, 2560x1440 or 3840x2160 and start.
Orbit renders a procedural 3D sculpture using signed distance fields and
a second reflection ray in a pixel shader. The render target uses the
selected resolution even when the window is smaller. A DirectX 12 device
at feature level 11_0 or above and the Windows shader compiler are required.
No DXR hardware is required. Keep the window visible. Esc stops the test.

The test warms up for one second then captures 15 seconds of frame intervals.
Each interval includes CPU work, presentation and waiting for GPU completion.
The window uses Present(0,0). Compositor, driver and display limits may apply.
Average FPS is total frames divided by capture time. The 1% low uses the
reciprocal of the mean duration of the slowest 1% of frames (rounded up).
P99 is the nearest-rank 99th percentile frame time. The chart groups samples
by peak duration. Compare the same resolution and display setup across runs.
This measures Orbit's rendering workload and does not predict game FPS.
Orbit results stay separate from suite history. On the 3D test tab Export
CSV saves one row per captured frame. Save before starting another 3D run.

Stress & stability
Select CPU, Memory, GPU or Combined. Click duration to cycle 15 seconds,
1, 5 or 15 minutes. Click Limit to choose 70–95 °C in 5-degree steps.
Default is 85 °C. Use a conservative limit for your hardware. Stay present,
save work first, maintain cooling, and stop with Escape if needed.

Optional temperature monitoring requires Libre Hardware Monitor running
and publishing Sensor data via its local WMI provider. Pulse does not install
drivers. It checks the hottest reported reading per CPU or GPU group roughly
once a second, rounded up, across all adapters. CPU and Memory use the CPU
group, GPU uses the GPU group and Combined uses both. This does not measure
DIMM temperature. Pulse requests a stop at the limit, on losing a monitored
group or if responses stop for over four seconds. A provider can report stale
or partial values. Missing groups have no automatic protection. Start anyway
requires your own monitoring. This is not a replacement for hardware thermal
protection. The limit applies only to the Stress tab workloads.

CPU checks four integer sequences against fixed results on up to 64 workers.
Memory fills a 128 MiB region with changing address-dependent patterns and
checks every word. GPU checks a rotating sample of four integer results per
Direct3D 11 dispatch against a CPU calculation. Combined runs concurrently.
Errors, cancellation, and incomplete tests are reported separately. Counts
are cumulative. Percent rate compares the late and early thirds of sampled
throughput, excluding boundary intervals. Background work and power management
also affect rate. A slowdown alone cannot diagnose throttling or failure.
Export CSV from Stress before the next stress run to keep the sample log.

Scores  /  comparing PCs
1. With all four cards enabled, click Quick to switch to Extended. Run all 12
   tests. Extended takes the median of three samples, Quick takes one.
2. Open Scores. Each profile keeps its own 1,000-point reference. The first
   usable run for that profile is pinned unless a reference already exists.
   On upgrade Pulse first looks for the oldest complete run in local history.
   To change it, select a run in History and click Set as reference. Stay in
   History and use View scores to inspect any saved run against that profile.
3. To compare machines, choose Export CSV on Results on the reference PC.
   On the other PC, open Scores and click Import reference CSV. This sets
   the reference for the imported profile. Run that same profile. The importer
   accepts original suite CSV files exported by Pulse 2.x and 3.0, and checks
   units, profile, identifiers and medians. Use files from trusted sources.
   Pulse cannot verify that someone else's reported hardware or data is true.
4. Click Test details for each median and point value. Export CSV from Scores
   produces a comparison report. To share measurements use Results instead.

A reference result scores 1,000. A higher result is faster on this workload.
Multiply the measured rate divided by the reference rate by 1,000. For
latency, divide reference time by measured time instead. Each component uses
the geometric mean of its test scores. The overall index is the geometric
mean of the four component scores, weighting them equally. Orbit and stress
tests do not affect this index. No population rankings or price estimates.
Results on different references cannot be compared directly.

A group requires all its tests and the overall score requires all 12.
If an initial reference is partial, run all tests and set the complete run
as reference from History. Stopped runs do not replace the scored run.
Quick and Extended reference metadata and medians are stored locally in
%LOCALAPPDATA%\PulseBench\ref3-q.dat and ref3-e.dat. Local history remains
compatible with 2.1 and later. No imported files are uploaded.

Version 3.1
Results now reports spread for completed Extended tests. The range divided
by the median highlights runs with more than 10% variation. This is a cue
to repeat the run after closing background tasks, not a failure threshold.
The optional pulse-cloud helper and Pulse-online.cmd launcher are documented
in cloud/README.md. Opening Pulse-3.1.exe directly remains fully offline.
