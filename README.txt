Pulse 1.0 | Windows 10 or 11, x64
Extract Pulse.exe and double-click it. No installation or administrator access is needed.
This build is unsigned. The source is included for review.

Close background apps and use a consistent power mode. Select cards to enable
or disable tests, click Quick run to switch duration, then Run benchmark.
Stop takes effect between batches. Export report saves the last run as text.

Higher throughput is better. Compare only the same tests and settings.
CPU measures single-threaded double-precision Mandelbrot iterations.
GPU uses the default hardware Direct3D 11 adapter at feature level 11.0.
Each 4-component vector goes through 64 arithmetic rounds. Synchronization
is included. This measures compute throughput, not game FPS.
Memory measures 64 MiB copies between two buffers, counting bytes copied once.
Storage writes and reads a temporary file in the Windows temp folder using
4 MiB unbuffered requests with write-through. The file is deleted on close.
Allow 128 MiB free for Quick or 512 MiB for Extended. Device caches may affect results.
Unavailable means the test could not run, for example due to driver support,
allocation failure or filesystem restrictions. This is not a health diagnostic.

Optional build from source with Zig 0.13.0 on PATH:
zig cc -target x86_64-windows-gnu -O2 -s -Wall -municode -Wl,--subsystem,windows Pulse.c -o Pulse.exe -lgdi32 -luser32 -ld3d11 -lcomdlg32 -ladvapi32
