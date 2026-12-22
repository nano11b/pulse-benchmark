"""Package an unsigned clean build offline. Only copy reviewed inputs from the source tree."""
from hashlib import sha256
from pathlib import Path
from struct import unpack_from
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
EXE = "Pulse-4.0.exe"
HELPER = "build/pulse-cloud.exe"


def release_image():
    data = bytearray((ROOT / EXE).read_bytes())
    pe = unpack_from("<I", data, 0x3C)[0]
    optional = pe + 24
    if (data[:2] != b"MZ" or data[pe:pe+6] != b"PE\0\0\x64\x86"
            or unpack_from("<H", data, optional)[0] != 0x20B
            or unpack_from("<H", data, optional + 68)[0] != 2):
        raise ValueError("expected Windows x64 GUI executable")
    if unpack_from("<Q", data, optional + 112 + 4*8)[0] or unpack_from("<I", data, optional + 64)[0]:
        raise ValueError("package before signing or setting the PE checksum")
    if (EXE.encode("utf-16le") not in data or b"PerMonitorV2" not in data
            or (ROOT / "assets/Pulse.manifest").read_bytes() not in data):
        raise ValueError("missing version metadata or outdated manifest")
    helper = (ROOT / HELPER).read_bytes()
    if b"4.0.0" not in helper or b"Pulse 4 Windows suite" not in helper or helper not in data:
        raise ValueError("rebuild both the GUI and the 4.0 helper")
    # Zig 0.13 writes wall-clock seconds in the PE header. Only normalize the release copy.
    data[pe+8:pe+12] = bytes(4)
    return bytes(data)


def inputs():
    yield EXE, release_image()
    for name in [HELPER, "Pulse-online.cmd", "README.txt", "README.md"]:
        yield name, (ROOT / name).read_bytes()
    for p in sorted((ROOT / "docs").rglob("*")):
        if not p.is_symlink() and p.is_file() and p.suffix.lower() in (".md", ".png"):
            yield p.relative_to(ROOT).as_posix(), p.read_bytes()


def package():
    DIST.mkdir(exist_ok=True)
    app, archive = DIST / EXE, DIST / "Pulse-4.0-Windows-x64.zip"
    files = dict(inputs())
    app.write_bytes(files[EXE])
    with ZipFile(archive, "w") as z:
        for name, data in files.items():
            info = ZipInfo(name)  # fixed timestamps regardless of the checkout time
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            z.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(archive) as z:
        if z.testzip() or z.read(EXE) != app.read_bytes():
            raise ValueError("invalid ZIP")
    lines = [f"{sha256(path.read_bytes()).hexdigest()}  {path.name}\n" for path in (app, archive)]
    (DIST / "Pulse-4.0-SHA256SUMS.txt").write_bytes("".join(lines).encode("ascii"))
    print("".join(lines), end="")


if __name__ == "__main__":
    package()
