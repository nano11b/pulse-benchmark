#!/usr/bin/python3
import argparse
import json
import os
from pathlib import Path
import signal
import sys
import suite as s


def main():
    parser = argparse.ArgumentParser(description="Pulse 3.3 for Debian")
    parser.add_argument(
        "--run", action="store_true", help="run the suite without a desktop"
    )
    parser.add_argument("--extended", action="store_true", help="three passes per test")
    parser.add_argument(
        "--tests", default=",".join(s.KEYS), help="comma-separated cpu,gpu,ram,disk"
    )
    parser.add_argument(
        "--folder", default=Path.home(), type=Path, help="storage test directory"
    )

    parser.add_argument(
        "--allow-software",
        action="store_true",
        help="allow software GL for diagnostics",
    )
    parser.add_argument("--version", action="version", version="Pulse 3.3.0")
    parser.add_argument(
        "--list-gpus", action="store_true", help="list EGL devices and exit"
    )
    parser.add_argument(
        "--gpu",
        type=int,
        default=-1,
        help="EGL device index, default -1 uses the system renderer",
    )
    args = parser.parse_args()
    if args.list_gpus:
        print("-1   /   System default", *s.gpu_names(), sep="\n")
        return 0
    try:
        s.select_gpu(args.gpu)
    except ValueError as exc:
        parser.error(str(exc))
    if not args.run:
        if not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
            parser.error("No display. Use --run for a headless benchmark.")
        from desktop import launch

        launch()
        return 0
    groups = args.tests.split(",")
    if set(groups) - set(s.KEYS):
        parser.error("Unknown test. Choose cpu,gpu,ram,disk.")
    signal.signal(signal.SIGINT, lambda *_: s.cancel())
    state = s.history()
    enabled = s.autosave()
    if enabled:
        try:
            s.restore(state)
        except (OSError, ValueError) as e:
            print("Could not load Cloudflare history", e, file=sys.stderr)
    r = s.run(groups, args.extended, args.folder, allow_software=args.allow_software)
    s.remember(state, r)
    failed = False
    if enabled and not r["stopped"]:
        try:
            if s.store("suite", r):
                print("Saved to Cloudflare", file=sys.stderr)
        except OSError as e:
            print("Cloudflare save failed", e, file=sys.stderr)
            failed = True
    print(json.dumps(r, indent=2))
    return 130 if r["stopped"] else 3 if failed else 2 if r["errors"] else 0


if __name__ == "__main__":
    sys.exit(main())
