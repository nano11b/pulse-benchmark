# Portable benchmark results

Select a completed suite in **Results** or **History**. The results table lists medians in native units. Select a measurement to inspect passes in recording order. The bars start at zero and scale to the highest observed pass for that test. Amber variation identifies runs with a sample coefficient of variation above 5% or at least one outlier, once three or more samples are available. A single pass cannot establish repeatability.

Use **Setup** to see the recorded hardware and workload settings. **Metrics** shows supplementary diagnostics. CPU scaling divides multi-thread throughput by single-thread throughput. An improvement of 2× means the multi-thread test completed twice as much work per second. Disk values here are mean completion times. These metrics do not affect reference scores. A dash indicates missing information.

Use **Set reference** to choose a 1,000-point baseline. Percent differences use normalized performance, so a lower latency earns a positive change. A mismatched configuration blocks scoring. An incomplete suite has no overall score.

## Sharing

**Hide identity** removes the date, run name, notes, favorite flag, processor and GPU names, drive letter, RAM description and OS string from exported reports. The test parameters, worker count, timing and measurements remain visible. They may still help identify a particular system. Check your export before sharing. The original record remains unchanged.

- **JSON** preserves settings, individual samples and diagnostics for automation or transfer.
- **CSV** contains one row per test, with repeated metadata so rows are usable in a spreadsheet. Pulse quotes text fields, doubles embedded quotes and prefixes a single quote for text beginning with a spreadsheet formula marker, whitespace or an apostrophe. A UTF-8 byte order mark assists spreadsheet import.
- **HTML** is a self-contained report with measurements, warnings, samples and diagnostics. It uses embedded styles and runs offline without scripts or requests. Open in a browser to print.
- **PNG** creates a 1440 × 940 summary using Windows Imaging Component. It omits notes and detailed pass data. Amber values indicate variable measurements.

A save first writes and flushes an exclusively created file in the destination folder. Pulse moves it into place after the encoder finishes. Command-line exports require a fresh filename.

## Import and schema

Choose **Import** and select an intact UTF-8 CSV or JSON suite file up to 256 KiB. Files cannot contain NUL bytes. CSV and JSON exports preserve decimal precision with 17 significant digits. Re-saving CSV from a spreadsheet may alter dates, labels or numbers and break import. Keep the original. HTML and PNG are presentation formats. Orbit, stress and monitor captures have separate schemas.

JSON uses `format` equal to `pulse.suite.v4`. This identifies the file schema. The separate `method` identifies the benchmark method. The current method is 4. Profile values 0 to 4 select Quick, Standard, Extended, Custom and Legacy. `groupMask` and `testMask` select groups and tests in UI order starting at bit zero. A test needs both bits enabled. Flags are 0 or 1. The temporary file size is `blocks × 4 MiB`. The elapsed and target times are in seconds.

The `measurements` array always contains the twelve tests in suite order. Each object carries `test`, `unit`, `median` and `samples`. Missing measurements use a zero median and an empty sample array. CSV leaves those cells blank. A zero supplementary metric means unavailable. Extra, duplicate and missing JSON keys are rejected. Object key order is flexible. Invalid Unicode, truncated records, inconsistent metadata, invalid numeric ranges and medians that disagree with the raw samples fail validation before the current result changes.

Earlier Pulse suite CSVs using the 14-column layout beginning with Date, Group and Test import as method 3 summaries. Pulse checks profile, worker consistency, test labels, units and medians. Only the summary is retained, matching historical binary records. These imports cannot establish a baseline for method 4, including a new run using the Legacy workload profile. A historical CSV does not prove its originating platform or measurement integrity. Treat external reports as user-supplied data.

## Verification

`tests/report.cpp` exercises all four encoders, anonymous export, UTF-8 and quoted text, multiline notes, invalid records, duplicate keys, malformed medians, size limits, safe file replacement and legacy CSV migration. The Windows x64 test was cross-compiled with Zig and run under Wine. Native Windows and non-English spreadsheet checks remain manual.
