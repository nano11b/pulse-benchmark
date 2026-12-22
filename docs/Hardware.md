# Hardware, monitoring and stress tests

## Inventory

Open **Dashboard → All details**. Select a different DXGI adapter or storage folder there. Pulse takes a startup snapshot of platform and power information. Refresh by restarting the app after changing hardware, a battery connection or a power plan.

- Windows reports processor groups, physical cores, logical processors, relative efficiency classes, aggregate cache capacities and available instruction sets. The highest efficiency-class identifier indicates the faster class. Lower classes are grouped. Hybrid and cache layouts can be obscured by firmware or a hypervisor. The registry MHz number is a static report.
- DXGI reports up to 32 non-software adapters. Dedicated and shared capacities are limits. Windows may share physical RAM with graphics. Driver version lookup uses the adapter LUID or the user-mode driver API. Direct3D feature probes test device support, while shader compilation, memory allocation and presentation can still fail at runtime.
- Physical RAM installed and RAM available to Windows come from distinct Windows APIs. The populated device count and configured transfer rate use SMBIOS type 17. No speed is shown if any populated module lacks that data. These fields do not establish channel topology.
- Storage model, bus and seek penalty use read-only metadata requests on the volume. Volumes behind RAID, virtualization, removable media or unusual controllers can hide these values. A seek penalty is a driver hint. It cannot definitively identify every SSD or HDD. Free space reflects the calling user's quota.
- Missing fields remain unavailable. Vendor-provided strings or virtualized counters may describe a guest machine or contain generic names.

## Sensor setup

1. Pulse runs on its own. For optional extra sensors, obtain [Libre Hardware Monitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) from its maintainer and run it separately. Follow its guidance about access and drivers. Pulse itself does not install a monitoring driver or request elevation.
2. Keep Libre Hardware Monitor running locally. Check its sensor values against your hardware. In Pulse, open **Monitoring** and wait several seconds. An em dash indicates an unavailable measurement. On a multi-adapter machine check which devices the provider actually covers.
3. If readings are missing, try the following read-only command in PowerShell. If no values appear, check that the provider is running and the current Windows account has access. Do not disable Windows security features to expose sensors.

```powershell
Get-CimInstance -Namespace root\LibreHardwareMonitor -ClassName Sensor |
  Select-Object Identifier, SensorType, Name, Value
```

The WMI query runs on a background thread about once a second. It keeps the highest reported values in each category across devices, including GPUs other than the selected adapter. Temperature sensors use CPU/GPU identifiers, never generic chassis thermal zones. Temperatures in (0, 200) °C round up for cutoff decisions. Invalid values, incomplete enumeration and data at least four seconds old are rejected. A provider that continually returns plausible frozen values cannot be detected reliably. GPU Core load, GPU memory, frequency, power and the fastest fan depend on matching provider labels. CPU clock falls back to Windows processor power information where available.

## Using the monitor

Click a metric in the table to chart it. **Logical CPUs** shows a load map in logical processor order. System CPU usage uses changes in cumulative non-idle time. The Windows per-processor query must return a complete set of at most 256 processors. On multi-group machines the total uses the arithmetic mean of those percentages. Missing counters stay blank. RAM usage is the fraction of usable physical memory currently unavailable.

Disk activity comes from Windows LogicalDisk performance counters for the selected drive letter in MiB/s. A mounted folder without a drive letter, inaccessible or disabled counters can leave this blank. Pulse read/write figures are the program's own process I/O counters in decimal MB/s and include non-disk operations.

Choose a 0.5, 1, 2 or 5 second interval and a 30, 60, 120 or 300 second range. The chart and arithmetic statistics use valid samples inside the visible time window. The separate disk and WMI probes refresh about once per second so adjacent samples can share a value. Phase ticks mark benchmark and stress activity. **Export CSV** writes the latest 601 or fewer buffered readings, elapsed seconds relative to the oldest row, phase and drive letter. Missing measurements are empty. The time series stays in memory until exported or replaced. It is separate from saved benchmark summaries.

### Monitoring cost

The page reports the running mean elapsed time of the UI sampling function. This includes collecting counters and copying data. It excludes asynchronous WMI, disk polling and chart painting. For measurements sensitive to interference, use the command-line benchmark, which does not start the monitoring UI.

An exploratory Wine test in a shared Linux environment ran eight 0.60 second single-worker floating point batches in the order off, on, on, off, on, off, off, on. The on condition called the real monitoring functions every 500 ms, with no chart rendering and no Libre Hardware Monitor provider. Mean UI sampler cost was 0.79 ms. Median throughput was 293.29 M iterations/s with sampling off and 281.26 with sampling on, a 4.1% difference. Samples ranged from 275 to 328 M iterations/s across the experiment. Background activity, run order and the small sample size prevent attribution of that difference to monitoring. Do not generalize these results to native hardware. Repeat paired runs on a quiet Windows PC with the intended provider and display settings before using the GUI for controlled performance comparisons.

## Stress safety

**Save your work, check cooling, and stay with the machine.** Instability, overheating and data loss are possible. Never rely on software to protect hardware. No Pulse controls change frequencies, voltages, firmware, fans or system protections.

- Select CPU, memory, GPU or any combination, 15 seconds to 15 minutes, and 25–100% target duty. Duty adds interruptible rests between verified batches, so actual utilization depends on scheduling, device overhead and workload duration. The configured duration includes startup.
- Choose a 60–95 °C cutoff within your hardware manufacturer's guidance. Check the warning. **Review & start** arms the test. **Confirm stress** starts it. Changing settings or sensor coverage requires renewed confirmation. Use **Stop** or **Esc** to request cancellation. Work already submitted to a graphics driver may take time to return.
- No compatible sensor means **no temperature cutoff for that category**. Even valid readings may cover only some devices. CPU and memory tests watch CPU sensors. GPU tests watch GPU sensors. CPU/GPU readings provide no direct DIMM protection. A missing source, failed query or stale snapshot after coverage begins stops the relevant test. The worker checks freshness while waiting for workloads independently of the UI timer.
- CPU workers check four xorshift32 sequences against known answers after 131,072 rounds each. Memory verifies a changing 128 MiB pattern. GPU checks sampled output from each compute dispatch. The first mismatch requests cancellation. Concurrent workers may report additional mismatches before stopping. Zero errors only describes the checks performed.
- The last test panel distinguishes completed, cancelled, incomplete, computation/device failures, lost readings and thermal stops. Export the report before starting another test. CSV includes the workload, target duration, duty, CPU worker count, threshold, initial coverage, final outcome, errors, elapsed samples, cumulative verified batches and temperatures. This report stays in memory until replaced or the app closes.

## Validation boundaries

The portable tests in `tests/telemetry.cpp` cover source disappearance, sensor limits, invalid values, timeout boundaries, workload masks, counter resets and malformed firmware. A Wine harness checked detection, live sampling, both page layouts, first-click arming, shutdown and injected cutoff and lost-reading events without applying a stress load. For native acceptance, compare inventory and logical group counts with Windows, test AC and battery reporting, compare values against the live provider, verify safe cancellation and provider loss on a supervised machine, and check high-core-count scheduling. Use injected sensor values for cutoff testing. Never heat a device to trigger a test.
