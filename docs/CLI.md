# Headless suite runs

Use a shell that waits for Windows GUI executables and captures standard output. For example, in PowerShell run

```powershell
& .\Pulse-4.0.exe --version | Out-Host
& .\Pulse-4.0.exe --run --tests 1 --seconds 0.25 --samples 3 --anonymous | ConvertFrom-Json
& .\Pulse-4.0.exe --run --profile quick --tests cpu,ram --output trial.json | Out-Null
$LASTEXITCODE
```

The CLI skips history, sync and GUI preferences. It writes JSON to stdout for valid measurements. The default suite includes storage writes. Use an explicit test list for automation. Order of flags is flexible.

| Option | Values |
|---|---|
| --profile | quick, standard (default), extended, custom, legacy |
| --tests | Comma-separated cpu, gpu, ram, disk or 1-based test IDs |
| --threads | 1 to available workers, capped at 256 |
| --samples, --seconds | 1–9 passes, 0.1–30 seconds per timed sample |
| --memory, --memory-threads | 1–4096 MiB per array and 1–32 workers |
| --queue-depth, --file-mib | 1–32, 4–4096 MiB in multiples of four |
| --folder | Existing local absolute Windows directory |
| --gpu | Zero-based adapter index |
| --output | New .json, .csv, .html or .png path |
| --anonymous | Withhold identifying metadata |

IDs in order are single thread, multi-thread, integer, compute, RAM read, write, copy, latency, sequential read, sequential write, random read and random write. Numeric workload overrides select Custom. Storage uses a fixed file size. Exit 0 indicates success, 1 startup failure, 2 invalid arguments or existing output, 3 unavailable measurements, 4 output error and 130 cancellation when the console signal reaches the process. A partial run can emit JSON and return 3. There is no headless stress command.
