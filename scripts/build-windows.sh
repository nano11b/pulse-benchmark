#!/bin/sh
# Cross-build from a POSIX host. Use build.cmd on Windows.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
case "${1:-}" in
  "")
    (cd cloud/client && CGO_ENABLED=0 GOOS=windows GOARCH=amd64 GOAMD64=v1 \
      go build -buildvcs=false -trimpath -ldflags="-s -w -X main.version=4.0.0" \
        -o ../../build/pulse-cloud.exe .)
    ;;
  --reuse-helper)
    test -f build/pulse-cloud.exe || { echo 'Build once without --reuse-helper first.' >&2; exit 1; }
    ;;
  *) echo 'Usage: sh scripts/build-windows.sh [--reuse-helper]' >&2; exit 2 ;;
esac
zig rc /:no-preprocess Cloud.rc build/Cloud.res
zig c++ @scripts/windows.rsp
