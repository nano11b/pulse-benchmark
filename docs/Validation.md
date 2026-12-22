# Release candidate validation

## Build evidence

The 3.3 baseline and 4.0 Windows x64 application cross-compiled using Zig and Go on Linux. The 4.0 build was repeated in a clean local clone. Four host fixtures and eight Windows fixtures passed under Wine. Debian's seven tests, the Go client tests and five Worker tests passed locally. CI configuration is included. Hosted jobs have not been run here.

Wine checks included CLI JSON, anonymization, invalid selection and existing-file refusal, actual CPU and memory samples, a small exclusive temporary file, GUI navigation, CPU cancellation, completed results and normal shutdown. All ten page layouts were inspected. Legacy library fixtures, partial results, invalid imports, missing hardware and synthetic sensor failures have automated coverage. Orbit and D3D11 were exercised with software graphics. No intensive physical storage or stress run was performed. No production sync, update deployment or publication was attempted.

## Architecture

Pulse.cpp assembles a Win32 application from header modules in one translation unit plus Scene.cpp and Sensors.cpp. src/app owns suite lifecycle and command parsing. src/core holds the model and statistics. src/benchmarks executes the frozen plan on a worker. Step and result notifications copy measurements on the UI thread. The worker publishes diagnostics on completion. src/graphics owns scene code and timing. src/hardware handles inventory, independent sensor polling, stress checks and monitor samples. src/ui draws the interface and dispatches commands. src/storage and src/reporting validate persisted and exchanged data. Cloud.h communicates with an embedded Go helper through anonymous pipes. Global state remains in the Windows shell.

## Limits and follow-up

- The release is unsigned. Windows 10/11 physical performance, safety and driver compatibility remain unverified. Wine hardware labels may be emulated.
- Suite history and references are separate from Orbit, stress and monitoring. These views export CSV. Their traces are session-only. Trends depend on compatible date strings. Only one Custom preset is persisted.
- GPU time and VRAM depend on driver support. One original 3D scene ships. Optional sensor coverage depends on the provider. Poll cost is measured, but the effect on benchmark throughput needs a controlled physical comparison.
- The UI uses custom GDI controls. Screen-reader semantics, extreme window shapes, high contrast, empty first launch on a fresh Windows profile and mixed-DPI transitions need further testing. The layout scales down on small screens.
- Cloud transport uses the existing service with new local framing. Live 4.0 round trips, failed connection recovery and signed update offers await staging. The published 3.3 build remains unchanged.

## Manual hardware checklist

- [ ] Start offline as a standard user on Windows 10 and 11. Verify empty history, migration from a backup, light/dark/system, keyboard operation, 100–200% scaling, minimum size and monitor changes.
- [ ] Repeat warmed CPU and RAM samples on hybrid and multi-group systems. Compare scaling, CPU time and variability with and without the sensor provider. Record ambient conditions and power mode.
- [ ] Test integrated and discrete adapters, missing D3D features, device loss, fullscreen cancellation, 4K and low VRAM. Cross-check frame timing with an independent capture.
- [ ] With owner approval, verify low disk space, alignment, cancellation and cleanup on supported filesystems. Confirm no existing file changes. Check write budget before longer runs.
- [ ] With owner approval and independent temperature monitoring, verify supervised load, error detection, cancellation, threshold stops and provider loss. Never disable hardware protections.
- [ ] Monitor process handles, GDI objects, memory and worker termination across repeated runs, shutdown during work and helper timeouts. Validate cloud retention, encryption, restore and deletion on a disposable staging account.
