# Local results and recovery on Windows

Pulse keeps its Windows data in `%LOCALAPPDATA%\PulseBench`. Each Windows user has a separate folder. The executable can run from a portable drive, but this folder stays on the PC.

| File | Contents |
| --- | --- |
| `history-v4.bin` | Up to 200 benchmark runs with samples, names, notes, favorites and system details |
| `references-v4.bin` | Up to 16 saved reference runs |
| `settings-v4.bin` | Preferences, monitor settings, custom workload and the chosen test folder |

Local history starts off. Enabling it permits Pulse to save the current history list, including entries loaded earlier in the session. Disabling it stops subsequent automatic local saves. It leaves previously saved files intact. Saving a reference is a separate explicit action. **Local files are unencrypted.** Treat notes, hardware details and paths as private. Keep a separate backup before changing machines, reducing retention or upgrading. For sharing, use the report export options instead of copying these files.

## Moving from earlier versions

Pulse reads existing Windows `runs21.dat` history and `ref3-q.dat` and `ref3-e.dat` references when the corresponding v4 file is absent. It leaves all three source files untouched. History and references migrate separately, on their next save. An empty but valid v4 file takes priority over older records. After migration, later changes in an older version do not merge automatically.

These x64 summaries have 864 bytes per run. They store the date, CPU, GPU, volume letter, pass count and twelve medians. Quick used one pass with one-second compute windows and a 128 MiB file. Extended used three passes with two-second windows and a 512 MiB file. The same summary layout was used for encrypted Windows suite records in Pulse 3.3.

Pulse assigns these records method 3 for comparison. It leaves sample counts and worker counts at zero to mark missing information. The original selection mask is unavailable, so a missing measurement may indicate an unsupported, skipped or failed test. The v4 Legacy preset still runs under method 4. It cannot be scored directly against historical summaries.

## Troubleshooting

1. If a file is invalid, inaccessible or from a newer version, Pulse blocks writes to that file for the session. Other valid collections remain usable. Damaged legacy history may yield only intact summaries.
2. Close all Pulse windows and back up the whole folder. Check free space and write access. If a second instance saved a newer collection, restart Pulse to load its changes. Concurrent edits do not merge.
3. If the warning persists, move the affected file to a safe backup location and restart. Moving a v4 file can make an older library visible again. Restore a known-good backup while Pulse is closed. No repair operation should overwrite the original.
4. If local storage is unavailable, export any new measurements you need before closing Pulse. The local directory and library files must be regular Windows paths that fit within the classic path limit. Pulse rejects reparse points at the library directory and file level.

## Implementation and verification

`src/storage/Library.h` stores a 24-byte PLB4 header, schema version 1, file type, item count, payload length and CRC-32. The checksum covers the entire file with its own field zeroed. It detects accidental damage and provides an optimistic concurrency check. It has no authentication role. Fields are encoded individually using little-endian Windows scalars, binary64 measurements, one-byte booleans and length-prefixed UTF-16 strings. Structure padding and unused text tails stay out of the payload.

Each entry has its own PE4 schema tag. The decoder bounds each field, rejects unexpected trailing data, validates settings and numeric ranges, and checks recorded method 4 medians against their samples. Saves take an exclusive temporary lock, check the previous file, flush a unique same-directory temporary file and request a write-through rename. A failure to persist an update is reported to the caller.

`tests/library.cpp` uses an isolated temporary directory. It covers first launch, legacy migration and partial recovery, opt-in settings, stale writers, lock contention, maximum capacities, invalid measurements, truncation, malformed text, future versions and checksum failure. No test reads or writes the user's Pulse directory.
