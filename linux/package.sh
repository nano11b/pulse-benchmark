#!/bin/sh
set -eu
umask 022
test "$(dpkg --print-architecture)" = amd64 || { echo "The SSE2 build targets amd64."; exit 1; }
mkdir -p build
dest=$(mktemp -d build/pulse.XXXXXXXX)
trap 'rm -rf "$dest"' EXIT
chmod 755 "$dest"
app=$dest/usr/lib/pulse-benchmark
install -d "$app" "$dest/DEBIAN" "$dest/usr/bin"
install -m 644 linux/desktop.py linux/suite.py linux/style.css linux/icon.svg linux/libpulsebench.so docs/orbit.png "$app/"
install -m 755 linux/pulse.py "$app/"
install -m 755 build/pulse-cloud "$dest/usr/bin/pulse-cloud"
install -Dm644 linux/icon.svg "$dest/usr/share/icons/hicolor/scalable/apps/pulse-benchmark.svg"
install -Dm644 linux/pulse-benchmark.desktop "$dest/usr/share/applications/pulse-benchmark.desktop"
install -Dm644 linux/README.md "$dest/usr/share/doc/pulse-benchmark/README.md"
install -Dm644 cloud/README.md "$dest/usr/share/doc/pulse-benchmark/Cloud.md"
cat >"$dest/usr/bin/pulse-benchmark" <<'LAUNCHER'
#!/bin/sh
exec /usr/bin/python3 -B "$(dirname "$(readlink -f "$0")")/../lib/pulse-benchmark/pulse.py" "$@"
LAUNCHER
chmod 755 "$dest/usr/bin/pulse-benchmark"
cat > "$dest/DEBIAN/control" <<CONTROL
Package: pulse-benchmark
Version: 3.3.0-1
Architecture: amd64
Section: utils
Priority: optional
Maintainer: Pulse Benchmark <222897500+nano11b@users.noreply.github.com>
Depends: libc6 (>= 2.34), libstdc++6, libgcc-s1, libepoxy0, libegl1, libgl1, python3 (>= 3.11), python3-gi, gir1.2-gtk-3.0, librsvg2-common
Recommends: xdg-utils, ca-certificates, smartmontools
Homepage: https://github.com/nano11b/pulse-benchmark
Description: Local CPU, GPU, memory and storage benchmarks
 Native workloads, a GTK dashboard, a headless runner, reference comparisons,
 and optional signed update checks and private cloud reporting.
CONTROL
dpkg-deb --root-owner-group -Zxz --build "$dest" build/pulse-benchmark_3.3.0-1_amd64.deb
