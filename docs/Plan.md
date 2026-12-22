# Pulse 4.0 engineering checklist

Base revision 9fc2dd7. Windows is the release target. Keep Debian and the deployed Worker compatible. Never publish from the build.

- [x] P0 • Audit native application, kernels, scene, sensors, optional helper, Debian client, Worker, tests and packaging. Rebuild 3.3 with Zig 0.13 and Go. Capture regression cases below.
- [x] P0 • Replace the unversioned summary with explicit settings, methodology, workload parameters and sample arrays. Protect legacy files and reject corrupt or incompatible comparisons. Verify scoring on fixtures.
- [x] P1 • Retire fixed-size canvas, scattered navigation, unlabelled actions and separate chart scales. Add keyboard operation, DPI changes, themes, real inventory and a consistent page hierarchy.
- [x] P0 • Resolve unsynchronized CPU starts and 64-thread cap, verify GPU work and disk reads, measure queue behavior, support cancellation. Fix stale sensor safety and frame truncation. Test without stressing physical devices.
- [x] P1 • Implement local opt-in history, encrypted sync compatibility, reports, named references, trends, automation and settings. Retain offline operation and separate old and new measurements.
- [ ] P0 • Run automated tests and Wine scenarios, inspect screenshots, check shutdown, document workloads and residual hardware risks, build from clean tree, hash portable artifacts.
- [ ] External validation • Native Windows 10/11, mixed DPI, multiple adapters, high-core systems, physical GPU timings, storage and guarded stress. See validation checklist before general release.

Changes are integrated in dependency order. Independent subsystems can be tested against the common model before the shell is switched over.
