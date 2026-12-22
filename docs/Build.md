# Build Pulse Benchmark 4.0 for Windows x64

Use a clean checkout and put [Zig 0.13.0](https://ziglang.org/download/) and [Go 1.27.5](https://go.dev/dl/) on PATH. Python 3.10 or newer runs the fixtures and creates the distribution. The compiler, resource packer and Go standard library are sufficient for the Windows build. The resulting executable requires no language runtime installation or administrator privileges.

## Windows

Run from Command Prompt in the checkout root. Close any running copy of the build first.

```bat
zig version
go version
build.cmd
python scripts\check.py
python scripts\package-windows.py
```

Stop on a failed step. Windows fixtures use synthetic data, temporary files and a short cancellation exercise. They do not launch stress tests or GPU rendering.

## Linux cross-build

```sh
sh scripts/build-windows.sh
python3 scripts/check.py
python3 scripts/check.py --wine wine64
python3 scripts/package-windows.py
(cd dist && sha256sum -c Pulse-4.0-SHA256SUMS.txt)
```

The first fixture run uses the x64 host compiler (`CXX`, default `g++`). The second uses Zig and a configured Wine runner with a working display, fonts and Windows Imaging Component support. Substitute `wine` or an executable wrapper path for `wine64` if needed. Without Wine, run those fixtures on Windows. Wine exercises code paths but cannot establish device accuracy or compatibility on a Windows installation.

Both builds use the same Zig arguments in `scripts/windows.rsp`. They disable floating-point contraction and do not link a C++ standard library. Keep `-UNDEBUG` on optimized test compilations so Zig retains assertions. The resource compiler embeds the application manifest, version, icon, Orbit preview and Go helper. The Windows build sets the helper version to 4.0.0 independently of Debian. The helper runs with the baseline x64 instruction set and has no third-party modules.

During C++ development only, `sh scripts/build-windows.sh --reuse-helper` reuses the previous helper. After changing Go sources, changing branches or preparing a release, run the full build. The included ICO has ten sizes from 16 to 256 pixels. To change its artwork, edit `scripts/make-icon.py` and regenerate with Pillow 13.

## Packaging and integrity

Package from a reviewed, clean tree. The script includes Markdown and PNG files under `docs`, both README files, `Pulse-online.cmd` and `build/pulse-cloud.exe`. Keep private data out of these paths. Packaging checks the helper against the embedded bytes and checks the PE architecture, version metadata, manifest and ZIP integrity.

| Path | Purpose |
| --- | --- |
| `Pulse-4.0.exe` | Development build with the linker's wall-clock timestamp |
| `dist/Pulse-4.0.exe` | Single-file release with a normalized COFF timestamp |
| `dist/Pulse-4.0-Windows-x64.zip` | Release executable, guide and optional companion tools |
| `dist/Pulse-4.0-SHA256SUMS.txt` | SHA-256 hashes of the two distribution files |

For reproducibility, compare **dist** outputs from clean trees with the same commit, line endings, host, Zig, Go, Python and zlib versions. Packaging fixes ZIP timestamps and permissions, sorts documentation and clears the unsigned release copy's PE timestamp. The development binary has a different hash. The script refuses an existing PE checksum or signature. It never signs, uploads or publishes files. Checksums verify file integrity when received from a trusted source. Windows may warn about an unknown publisher.

In PowerShell, compare these hashes against the two lines of the trusted checksum file.

```powershell
Get-FileHash .\dist\Pulse-4.0.exe, .\dist\Pulse-4.0-Windows-x64.zip -Algorithm SHA256
Get-Content .\dist\Pulse-4.0-SHA256SUMS.txt
```

## Optional helper

Launch the executable directly for ordinary use. The extracted ZIP also supports an optional update prompt. In Command Prompt, set `PULSE_AUTO_UPDATE=1` before running `Pulse-online.cmd`. The launcher asks before starting a newer verified download. A failed check falls back to the bundled executable. The helper is a separate console command for the launcher and vault maintenance. Use the matching copy in the extracted `build` directory.

To **permanently erase** all suite saves in one cloud vault for the current device, run only the applicable command below while cloud saving is enabled. The helper requires the original device key. These commands do not remove local history.

| Command | Deletes |
| --- | --- |
| `build\pulse-cloud.exe erase-cloud suite4` | Windows 4.0 suite saves |
| `build\pulse-cloud.exe erase-cloud suite` | Legacy 3.3 suite saves |

## Continuous integration

`.github/workflows/build.yml` defines a Windows build, fixture suite and local package check. The packaged CLI must print version 4.0.0 and reject test number zero without starting a benchmark. A separate Linux job runs the portable fixtures, Go and Worker tests, and existing Debian regressions. The Debian checks include a small temporary file and a simulated sensor loss. The workflow has read-only repository permissions. It does not deploy to Cloudflare or publish releases.
