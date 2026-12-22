# Benchmark suite · method 4

Method 4 is the Windows suite protocol. Application and protocol versions are independent. A run samples the selected tests in order, with sequential writes preceding reads. Each pass recreates worker state, device resources and temporary storage. CPU, shader and memory tests use QueryPerformanceCounter and report **completed work divided by actual elapsed time**, including the last whole batch. They can exceed the target window. Disk tests use a fixed amount of work. The sum of timed windows excludes preparation, disk time, supplemental diagnostics and teardown.

| Profile | Passes | Window per test | Memory per array | File per pass |
| --- | ---: | ---: | ---: | ---: |
| Quick | 1 | 1 s | 128 MiB | 128 MiB |
| Standard | 3 | 1 s | 128 MiB | 128 MiB |
| Extended | 5 | 2 s | 128 MiB | 512 MiB |
| Custom | 1–9 | 0.1–30 s | 1–4096 MiB | 4–4096 MiB in 4 MiB steps |
| Legacy | 1 | 1 s | 64 MiB | 128 MiB |

Legacy keeps the 3.0 CPU algorithms, shader, alternating two-array memory kernel, latency loop and Quick defaults. It uses the current CPU start barrier, GPU readback checks and safer storage protocol. Historical Pulse 3 summaries lack raw samples and thread metadata. Never combine them with newly measured Legacy results.

Start with Standard for comparisons. Use the same workload selection, power plan, device, drive, sample count and ambient conditions. Close other workloads and let the machine cool between runs. The UI flags recent CPU activity of at least 20% when a utilization sample is available. It cannot detect every source of interference. Results include scheduling delays and simultaneous activity from other processes. UI callbacks and file export occur outside measurement windows.

## Processor

- **Single thread** and **Multi-thread** count completed double-precision Mandelbrot iterations per second in millions. A batch covers 128 × 128 points, up to 100 iterations per point. The horizontal shift comes from a deterministic 16-value sequence. The kernel checks the total iteration count against a known result for each shift. FP contraction is disabled in the release build.
- **Integer mix** counts millions of xorshift32 updates per second. Each has three dependent shift/XOR pairs. Workers validate a known 131,072-step sequence before timing. The final state is consumed after joining.
- **Scaling** is multi-thread throughput divided by single-thread throughput. It reflects simultaneous multithreading, shared caches, power budgets, core mix and the scheduler. A ratio below the number of logical processors is common.
- **Matrix** is a separate, unscored single-worker diagnostic with the first single-thread test. It multiplies 64 × 64 FP32 matrices for about 100 ms, counting two operations per multiply-add. It uses SSE or scalar arithmetic and checks a reference element. This is a small hot working set.

Each CPU or bandwidth worker first warms up for roughly 80 ms. Observed batch rate sets the clock-check interval near 1 ms or one batch, whichever is longer. Workers signal readiness, then wait for a common start. The timer includes release of the gate through the latest worker finish. Startup, array initialization and joining are excluded. Stop is checked between batches. The worker limit is 256 for CPU and 32 for memory. On multi-group systems workers are assigned to processor groups in enumeration order. Windows chooses the exact cores, including on hybrid systems. A group assignment failure or partial launch invalidates that sample. No affinity changes are made to unrelated threads or processes.

## Graphics

Shader compute uses Direct3D 11 feature level 11.0 and the system D3DCompiler 47. Each dispatch covers 1,024 groups of 256 float4 vectors. Each vector undergoes 64 rounds of shuffled multiply-add and fractional reduction. After one warm-up batch, each timed batch dispatches eight times and synchronizes through a 16-byte staging readback. The sampled vector rotates and must be nonzero, finite and within range. This is a sanity check. The separate GPU stress workload instead checks exact integer results.

- **M vectors/s** includes CPU submission, dispatch, readback, synchronization and sample validation.
- **GPU ms** is the timestamp difference around the first measured eight dispatches divided by eight. It excludes the subsequent readback. A missing, late or disjoint query leaves this diagnostic unavailable. A mapping wait polls for cancellation with an eight-second timeout. Driver calls can still block.
- **Buffer copy GB/s** uses one warm-up and eight alternating 32 MiB device-buffer copies. Timing includes CPU submission and a final verified 16-byte readback. Payload is counted once per copy. This measures end-to-end API throughput. Caching, unified memory, drivers and virtual adapters can substantially change it.

The diagnostic dispatch time is from the last successful sample. Copy throughput is measured once when available. Neither changes the score. Orbit is an independent DirectX 12 frame-time test.

## Memory

Read, write and copy divide each array into disjoint 64-byte-aligned partitions. Worker count applies to bandwidth only. The runtime checks SSE2 availability for the streaming checksum and matrix diagnostic and includes scalar fallback kernels. Chunks are at most 4 MiB. Reads accumulate and check every word. Writes and copies call the runtime through volatile function pointers and check both ends of each chunk. Decimal GB/s counts the payload once, including for copy. Copy allocates two arrays. Modern profiles require 128 MiB available physical memory beyond the requested arrays at preflight. Other applications can change availability during a test.

Latency builds one deterministic randomized cycle across 64-byte lines. One dependent load selects the next index. The timed loop includes index bounds checks and one clock check per 65,536 loads after a warm-up batch. The result is nanoseconds per load. Smaller diagnostic probes use 16 KiB, 256 KiB and 4 MiB sets when they fit in the configured array. These illustrate working-set effects, without assuming any specific cache level. The diagnostics are unscored and absent from Legacy.

## Storage and data safety

**Selecting any drive workload writes data**, including for read-only measurements. A pass creates a fresh, exclusively opened temporary file using CREATE_NEW, with deletion on close. It requires free space for the file plus 32 MiB and a logical sector size dividing 4 KiB. Unavailable folders, collisions, incompatible alignment and unsupported file systems can make the result unavailable. Never benchmark a volume that cannot safely accommodate the file.

- Sequential operations use 4 MiB transfers at queue depth one. The initial fill supplies the sequential write result if selected.
- Random operations use 4 KiB requests at deterministic pseudo-random offsets with replacement, four requests per 4 MiB of file. Queue depth is a maximum of 1–32, limited by remaining requests. The queue drains at the end. Short runs can spend much of the test below the configured depth.
- Estimated bytes written per pass are file size plus file size divided by 256 if random writes are enabled. This excludes metadata, cache effects, SSD write amplification and controller behavior. Avoid unnecessary passes on write-sensitive media.
- Overlapped I/O requests no Windows data buffering and write-through. Drive and controller caches may still participate. Each 4 MiB block uses the same pseudo-random payload with position-specific markers. Compression or deduplication can affect results.
- Throughput counts decimal MB/s or completed 4 KiB requests per second. Timing includes request preparation, submission, waiting, marker checks on reads and a final flush on writes. A separate check reads the final random write back outside the timer. Latency is mean microseconds from submission through observed completion in the last successful sample, including queueing and polling but excluding the final flush.
- Cancellation requests CancelIoEx for pending transfers, then waits for completion before releasing buffers. A stalled driver or synchronous flush can delay shutdown. A request unresolved for 30 seconds in the polling loop invalidates that measurement.

## Validation limits

The deterministic fixtures exercise known CPU outputs, scalar and SIMD agreement, cache-line cycles, storage bounds, marker corruption, cancellation and missing devices. Wine smoke tests exercise control flow only. Native Windows validation is still required for heterogeneous processors, group affinity, GPU query accuracy, storage behavior across file systems and hardware-specific resource limits.
