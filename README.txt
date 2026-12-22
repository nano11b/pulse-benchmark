PULSE BENCHMARK 4.0   |   WINDOWS x64 USER GUIDE

Start Pulse-4.0.exe directly. No installer is required. If Windows flags the
unsigned binary, verify its source and use Get-FileHash -Algorithm SHA256
before deciding whether to run it. The optional Pulse-online.cmd launcher
uses build\pulse-cloud.exe for update offers only when PULSE_AUTO_UPDATE=1.

PREPARE
Connect AC power, close background tasks, wait for idle and keep power
settings and ambient temperature consistent. Dashboard > All details shows
adapters, platform, firmware and the active volume. Drive health needs
smartmontools and device access. Unavailable values remain blank or marked.
Wine and virtual machines may expose synthetic adapter names.

MEASURE
Benchmarks lets you toggle whole groups or individual rows. Click a parameter,
type its value and press Enter. Edits save a Custom profile. Quick measures
once, Standard three times and Extended five times. Legacy uses earlier
workloads with current timing and safety checks. See docs/Workloads.md.
Even disk reads need temporary writes. Check free space and estimated wear.
Settings > Default test folder persists the selection for future sessions.
Use F5 for the suite, Esc to stop, Tab and Enter to choose controls, and
Ctrl+1 through Ctrl+9 to switch pages. Hover over controls for details.

3D GRAPHICS
Choose a GPU, resolution, quality and window mode. Run Orbit and keep the
scene visible. Compare identical settings only. Use a fresh name for the
frame CSV. See docs/Orbit.md for warm-up, timing and sample requirements.

MONITOR AND STRESS
Select a metric, graph range or logical CPU view. Monitoring CSV includes
phase labels. Libre Hardware Monitor must be running with its WMI provider
available for optional readings. See docs/Hardware.md. Pulse installs no
drivers. Missing sensors mean no corresponding thermal cutoff. CPU/GPU
readings cannot protect DIMMs. Save other work and supervise tests.
Review the warning and confirm only if safe. Press Esc to stop. Passing a
stress test cannot guarantee hardware stability.

REVIEW
Select rows in Results for samples. Cycle Setup and Metrics for configuration
and diagnostics. Compare uses a named reference and up to two other runs.
History searches hardware, dates, names and notes. Select a row to edit or
favorite it. Choose a metric to graph compatible dated runs. Retention
applies on insertion and protects favorites. See docs/Scoring.md.
Import accepts Pulse CSV and JSON. HTML and PNG are presentation formats.
Hide identity starts on for copies and suite exports. Inspect before sharing.

STORAGE AND PRIVACY
Local history is off by default. Turning it on saves current runs, including
imported and restored records, in unencrypted Windows user storage. Turning
it off preserves existing files. Settings and explicitly saved references
persist separately. See docs/Library.md for migration and corruption recovery.

Cloudflare auto-save is independent. Existing consent and the device key
carry over. With consent, completed suite results and Orbit and stress
summaries are encrypted locally before upload. Recent suite history restores
on launch or Settings > Refresh. Method 4 uses a separate encrypted namespace
with up to 20 records. The helper can also read 3.3 records. History edits
stay local. There is no offline retry queue. Keep the original Windows
profile and device key. To erase remote suite history while consent is on,
run build\pulse-cloud.exe erase-cloud suite4 for 4.0 or replace suite4 with
suite for 3.3. This permanently deletes those remote records.

TROUBLESHOOTING
If graphics fail, check hardware acceleration, feature support and drivers.
For unavailable disk results, select a short writable path with free space.
For missing readings, check provider access and sensor freshness. If the
helper fails, close Pulse and check local app data permissions. Pulse refuses
an extracted helper that differs from its bundled copy. For inconsistent
results, repeat after cooling and check the Monitoring page. See
docs/Validation.md for release limitations and docs/CLI.md for automation.
