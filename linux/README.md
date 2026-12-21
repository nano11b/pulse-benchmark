# Pulse 3.2 for Debian

Built for Debian 12 or 13 on amd64. Tested on Debian 13. The native C++ engine
shares CPU and memory kernels with Windows. The desktop is GTK 3. No browser
or Wine is needed. Use a regular user account after installation.

## Install

From the directory containing the package, run

```sh
sudo apt install ./pulse-benchmark_3.2.0-1_amd64.deb
pulse-benchmark
```

The package also adds Pulse Benchmark to the application menu. Use
`sudo apt remove pulse-benchmark` to uninstall. The package is unsigned.

## Run without a desktop

```sh
pulse-benchmark --list-gpus
pulse-benchmark --run --gpu 0 --tests gpu
pulse-benchmark --run --output results.csv
pulse-benchmark --run --extended --tests cpu,ram --output results.json
pulse-benchmark --run --tests disk --folder /mnt/my-drive
```

The CLI writes detailed JSON to stdout. Exit codes are 0 for success, 2 for
unavailable tests or invalid arguments, and 130 for interruption. Use Ctrl+C
or Esc in the desktop. The CLI does not modify desktop history.

Use an index from `--list-gpus`. The default of -1 follows the system renderer.
The System tab also selects the GPU for compute, Orbit and stress tests.
Some drivers expose only the default device. Temperature sensors may cover
other devices. Use **System → SMART health** or `pulse-cloud health` for a
read-only drive scan. This needs smartmontools 7+ and device permissions.
Unavailable counters are omitted. Back up important data independently.

## Tests

- Quick runs one 1 s compute sample. Extended uses three 2 s samples and
  reports the median. A spread above 10% warrants a repeat under quieter
  conditions. Spread is (maximum − minimum) / median.
- CPU uses one or up to 64 affinity-visible threads. Container CPU quotas
  can be lower. RAM uses 64 MiB blocks and a randomized dependent load chain.
- Shader compute uses desktop OpenGL 4.3 and EGL. Mesa headless rendering
  is supported. Software rendering is skipped unless the CLI diagnostic
  flag `--allow-software` is used. Software GPU results are excluded from
  desktop scoring. A missing driver leaves the other components usable.
- Storage writes 128 MiB per Quick pass or 512 MiB per Extended pass and
  performs sequential and random 4 KiB operations. The test uses an
  unlinked temporary file, direct I/O and synchronous writes. Allow at least
  32 MiB additional space. Filesystems without direct I/O can reject it.
- Orbit uses a 1 s warm-up and a 15 s offscreen OpenGL capture with a
  scaled preview. Frame times include synchronization and preview transfer.
  Compare Orbit only within the same OS, renderer and resolution. Software
  Orbit rendering is labeled separately.
- Stress checks integer calculations, a changing 128 MiB memory pattern and
  rotating GPU samples. Combined means CPU and RAM. All adds hardware graphics.
  Pulse checks supported Linux hwmon CPU and GPU readings at roughly 1 Hz.
  Stop with Esc. If a monitored group disappears or reaches the threshold
  Pulse requests a stop. CPU readings cannot protect DIMMs. Incomplete or stale
  sensors are possible. Supervise every run and monitor heat independently.
  A clean run does not rule out hardware faults.

## Results and privacy

History retains the last 20 desktop runs under
`$XDG_STATE_HOME/pulse-benchmark` or `~/.local/state/pulse-benchmark`. Reference
scores use a separate baseline for Quick and Extended. Each profile's first
usable run establishes 1,000 points. Use Results to change it or import an
original Pulse suite CSV. Select History to see component scores. A complete
overall score needs all 12 tests. Groups have equal weight. Latency is inverted.
Use the same platform, drivers and settings for a meaningful comparison.

Results flags a possible regression when throughput falls or latency rises
by at least 10% relative to the median of three to five recent comparable
desktop runs. Hover over highlighted medians for details. The CLI prints the
same warnings in `regressions`, keyed by zero-based test index.

**Results → Save PDF** creates a one-page suite report. The command-line
equivalent is `pulse-cloud pdf results.csv results.pdf`. **History → Sync history**
asks before sending saved summaries including timestamps. A separate private
`pulse-history.json` is downloaded beside history. Leaderboard sharing is a
separate command in the cloud guide.

Results exports CSV by default or JSON when the file name ends in .json.
Files can contain CPU and GPU descriptions. Orbit and Stress each export
their own time series. Cloud checks require explicit configuration. The upload
button sends only numeric medians and profile, platform and version after
confirmation. See the [cloud guide](../cloud/README.md) or the installed
`/usr/share/doc/pulse-benchmark/Cloud.md`.

## Build from source

Install the following dependencies, plus Go 1.23+ on PATH for the helper.
From the repository root run

```sh
sudo apt install g++ make libepoxy-dev python3-gi gir1.2-gtk-3.0 librsvg2-common dpkg-dev
make
make test
linux/pulse.py
make deb
```

The package appears in `build/`. The desktop development build finds
`pulse-cloud` on PATH if installed. No helper is needed for offline testing.
