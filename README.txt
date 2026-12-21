Pulse 2.2  |  Windows 10/11 x64

Open the portable executable. It is unsigned. No browser, installation, extra
runtime or administrator access is required. To build, install Zig 0.13.0 on
PATH and run build.cmd in this folder. Code uses Win32 and Direct3D directly.

Select test cards, select Quick or Extended, then run the benchmark.
Tab and Space also work. Escape requests cancellation after the current batch.
Results shows passes and medians. Export CSV writes the most recent run.
Close other workloads and use the same power mode, version and settings for
comparisons. No global scores are estimated.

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
