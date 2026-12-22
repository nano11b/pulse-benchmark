"""Run deterministic native fixtures with the host compiler or Zig for Windows."""
import argparse
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PORTABLE = ("core", "engine", "orbit_stats", "telemetry")
WINDOWS = {
    "library": ["-lshell32", "-lole32"],
    "engine_windows": ["-ld3d11", "-luser32", "-luuid"],
    "orbit_windows": ["Scene.cpp", "-lgdi32", "-luser32", "-ldxgi", "-luuid"],
    "report": ["-lwindowscodecs", "-lole32", "-luuid", "-lgdi32", "-luser32", "-lshell32"],
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wine", metavar="RUNNER", help="run all Windows fixtures via a Wine executable or wrapper")
    args = parser.parse_args()
    windows = os.name == "nt" or bool(args.wine)
    compiler = (["zig", "c++", "-target", "x86_64-windows-gnu", "-fno-rtti",
                 "-fno-exceptions", "-nostdlib++", "-s"] if windows else [os.getenv("CXX", "g++")])
    flags = ["-std=c++17", "-ffp-contract=off", "-O2", "-UNDEBUG", "-Wall"]
    (ROOT / "build").mkdir(exist_ok=True)
    runner = [args.wine] if args.wine else []
    for test in PORTABLE + (tuple(WINDOWS) if windows else ()):
        output = ROOT / "build" / (test + (".exe" if windows else ""))
        print("Testing", test, flush=True)
        subprocess.run(compiler + flags + [f"tests/{test}.cpp", "-o", str(output)] + WINDOWS.get(test, []),
                       cwd=ROOT, check=True)
        subprocess.run(runner + [str(output)], cwd=ROOT, check=True, timeout=90)


if __name__ == "__main__":
    main()
