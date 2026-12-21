"""Native test runner, report format and local comparisons for Pulse."""

import csv
import ctypes as c
from datetime import datetime
import json
import math
import mmap
import os
from pathlib import Path
import random
import shutil
from statistics import median, geometric_mean
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parent
STATE = (
    Path(os.getenv("XDG_STATE_HOME") or Path.home() / ".local/state")
    / "pulse-benchmark"
)
GROUPS = ("Processor", "Graphics", "Memory", "Storage")
KEYS = ("cpu", "gpu", "ram", "disk")
NAMES = (
    "Single thread",
    "Multi-thread",
    "Integer mix",
    "Shader compute",
    "Read",
    "Write",
    "Copy",
    "Latency",
    "Sequential read",
    "Sequential write",
    "4 KiB read",
    "4 KiB write",
)
UNITS = (
    "M iter/s",
    "M iter/s",
    "M ops/s",
    "M vectors/s",
    "GB/s",
    "GB/s",
    "GB/s",
    "ns",
    "MB/s",
    "MB/s",
    "IOPS",
    "IOPS",
)
GROUP = (0, 0, 0, 1, 2, 2, 2, 2, 3, 3, 3, 3)
HEADER = "Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume".split(
    ","
)
ORDER = (0, 1, 2, 3, 4, 5, 6, 7, 9, 8, 10, 11)
MIB = 1024**2
native = c.CDLL(str(ROOT / "libpulsebench.so"))
NOTIFY = c.CFUNCTYPE(None)
FRAME = c.CFUNCTYPE(None, c.c_void_p, c.c_double, c.c_double)
for name, result, args in (
    ("device_count", c.c_int, []),
    ("select_device", c.c_int, [c.c_int]),
    ("measure", c.c_double, [c.c_int, c.c_int, c.c_double]),
    ("graphics", c.c_double, [c.c_char_p, c.c_double]),
    ("orbit", c.c_int, [c.c_int, c.c_int, c.c_double, FRAME]),
    ("cancel_run", None, [c.c_int]),
    ("verify_gpu", c.c_int, [c.c_double, NOTIFY]),
    ("verify", c.c_int, [c.c_int]),
):
    method = getattr(native, name)
    method.argtypes, method.restype = args, result
cancelled = threading.Event()


def reset():
    native.cancel_run(0)
    cancelled.clear()


def cancel():
    cancelled.set()
    native.cancel_run(1)


def read(path, default=""):
    try:
        return Path(path).read_text().strip()
    except OSError:
        return default


def system():
    cpu = next(
        (
            line.split(":", 1)[1].strip()
            for line in read("/proc/cpuinfo").splitlines()
            if line.startswith("model name")
        ),
        "Unknown processor",
    )
    mem = int(read("/proc/meminfo").split()[1])
    return dict(
        cpu=cpu,
        workers=min(len(os.sched_getaffinity(0)), 64),
        ram=f"{mem / 1048576:.1f} GiB",
        gpu="Not tested",
        board=read("/sys/class/dmi/id/board_name", "Unknown"),
        kernel=os.uname().release,
    )


def software(name):
    return any(
        x in name.lower()
        for x in (
            "llvmpipe",
            "swiftshader",
            "softpipe",
            "swrast",
            "software rasterizer",
        )
    )


gpu_index = -1


def select_gpu(index):
    global gpu_index
    if not native.select_device(index):
        raise ValueError("Unknown GPU. Run --list-gpus for available indices.")
    gpu_index = index


def gpu_names():
    names = []
    try:
        for i in range(native.device_count()):
            buf = c.create_string_buffer(256)
            name = "OpenGL 4.3 unavailable"
            if native.select_device(i) and native.graphics(buf, 0):
                name = buf.value.decode(errors="replace")
                if software(name):
                    name += " (software)"
            names.append(f"{i}   /   {name}")
    finally:
        select_gpu(gpu_index)
    return names


def temps():
    found = {}
    for chip in Path("/sys/class/hwmon").glob("hwmon*"):
        name = read(chip / "name")
        group = (
            "cpu"
            if name in ("coretemp", "k10temp", "zenpower", "cpu_thermal")
            else (
                "gpu" if name in ("amdgpu", "nouveau", "i915", "xe", "nvidia") else None
            )
        )
        if group:
            for p in chip.glob("temp*_input"):
                raw = read(p)
                if raw.isdecimal() and 0 < int(raw) < 200000:
                    found[group] = max(found.get(group, 0), int(raw) / 1000)
    return found


def disk(folder, blocks, report):
    """Unlink the temporary file immediately. Never fall back to cached I/O."""
    if shutil.disk_usage(folder).free < (4 * blocks + 32) * MIB:
        raise OSError("Insufficient free space")
    rng = random.Random(19)
    fd, path = tempfile.mkstemp(dir=folder, prefix=".pulse-")
    try:
        os.unlink(path)
        import fcntl

        fcntl.fcntl(fd, fcntl.F_SETFL, fcntl.fcntl(fd, fcntl.F_GETFL) | os.O_DIRECT)
        with mmap.mmap(-1, 4 * MIB) as data:
            data[:] = os.urandom(len(data))
            for i in (9, 8, 10, 11):
                size = 4096 if i >= 10 else len(data)
                count = 4 * blocks if i >= 10 else blocks
                with memoryview(data)[:size] as buf:
                    start = time.monotonic()
                    for j in range(count):
                        if cancelled.is_set():
                            return
                        offset = (
                            rng.randrange(blocks * 1024) * 4096 if i >= 10 else j * size
                        )
                        if i % 2:
                            buf[:4] = j.to_bytes(4, "little")
                            n = os.pwritev(fd, [buf], offset, os.RWF_DSYNC)
                        else:
                            n = os.preadv(fd, [buf], offset)
                            if i == 8 and int.from_bytes(buf[:4], "little") != j:
                                raise OSError("Read verification failed")
                        if n != size:
                            raise OSError("Short transfer")
                    if i % 2:
                        os.fdatasync(fd)
                    elapsed = time.monotonic() - start
                report(i, (count if i >= 10 else count * size / 1e6) / elapsed)
    finally:
        os.close(fd)


def run(groups, extended, folder, progress=lambda *args: None, allow_software=False):
    info = system()
    info["gpu_index"] = gpu_index
    if "disk" in groups:
        try:
            info["volume"] = os.stat(folder).st_dev
        except OSError:
            pass
    passes = 3 if extended else 1
    report = dict(
        version="3.2",
        date=datetime.now().isoformat(timespec="seconds"),
        system=info,
        profile="Extended" if extended else "Quick",
        samples=[[] for _ in NAMES],
        errors={},
        selected=list(groups),
        stopped=False,
    )
    chosen = [i for i in ORDER if KEYS[GROUP[i]] in groups]
    total = passes * len(chosen)
    done = 0

    def save(i, v, error=""):
        nonlocal done
        if cancelled.is_set():
            return
        if error or not (v > 0 and math.isfinite(v)):
            report["errors"][str(i)] = error or "Test unavailable"
            v = None
        report["samples"][i].append(v)
        done += 1
        progress(done, total, i, v, report["errors"].get(str(i), ""))

    for p in range(passes):
        for i in chosen:
            if cancelled.is_set():
                break
            if i >= 8 and i != 9:
                continue
            progress(done, total, i, None, "Running")
            if i == 9:
                try:
                    disk(folder, 128 if extended else 32, save)
                except OSError as e:
                    for j in (9, 8, 10, 11):
                        if len(report["samples"][j]) == p:
                            save(j, 0, "Direct I/O failed: " + str(e))
            elif i == 3:
                renderer = c.create_string_buffer(256)
                if not native.graphics(renderer, 0):
                    save(i, 0, "OpenGL 4.3 unavailable")
                    continue
                info["gpu"] = renderer.value.decode(errors="replace")
                if software(info["gpu"]) and not allow_software:
                    save(i, 0, "Software renderer detected")
                else:
                    save(i, native.graphics(renderer, 2 if extended else 1))
            else:
                save(i, native.measure(i, info["workers"], 2 if extended else 1))
    report["stopped"] = cancelled.is_set()
    return report


def metrics(samples):
    if not samples or any(x is None or not math.isfinite(x) or x <= 0 for x in samples):
        return None, None
    mid = median(samples)
    return mid, 100 * (max(samples) - min(samples)) / mid if len(samples) == 3 else None


def scores(current, base):
    out = [None] * 5
    if (
        not base
        or current["profile"] != base["profile"]
        or current["stopped"]
        or base["stopped"]
    ):
        return out
    for g in range(4):
        if g == 1 and any(software(r["system"]["gpu"]) for r in (current, base)):
            continue
        ratios = []
        for i, group in enumerate(GROUP):
            if g != group:
                continue
            a, b = [metrics(r["samples"][i])[0] for r in (current, base)]
            if not a or not b:
                break
            ratios.append(b / a if i == 7 else a / b)
        else:
            out[g] = 1000 * geometric_mean(ratios)
    if all(out[:4]):
        out[4] = geometric_mean(out[:4])
    return out


def export(report, path):
    path = Path(path)
    if path.suffix.lower() == ".json":
        path.write_text(json.dumps(report, indent=2) + "\n")
        return
    info = report["system"]

    def safe(s):
        return "'" + s if s.lstrip().startswith(("=", "+", "-", "@")) else s

    with path.open("w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(HEADER)
        for i, values in enumerate(report["samples"]):
            if KEYS[GROUP[i]] not in report["selected"]:
                continue
            mid, _ = metrics(values)
            state = "Stopped" if report["stopped"] else "OK" if mid else "Unavailable"
            nums = [
                "" if x is None else f"{x:.5f}"
                for x in [mid] + values + [None] * (3 - len(values))
            ]
            w.writerow(
                [
                    report["date"],
                    GROUPS[GROUP[i]],
                    NAMES[i],
                    UNITS[i],
                    *nums,
                    state,
                    info["workers"],
                    report["profile"],
                    safe(info["cpu"]),
                    safe(info["gpu"]),
                    "",
                ]
            )


def save_state(state):
    STATE.mkdir(mode=0o700, parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile("w", dir=STATE, delete=False) as f:
        json.dump(state, f)
    os.replace(f.name, STATE / "history.json")


def history():
    try:
        state = json.loads((STATE / "history.json").read_text())
        if isinstance(state["runs"], list) and isinstance(state["references"], dict):
            return state
    except (OSError, ValueError, KeyError, TypeError):
        pass
    return {"runs": [], "references": {}}


def regressions(current, previous):
    """Compare medians from up to five earlier comparable runs per test."""
    warnings = {}
    if current["stopped"]:
        return warnings
    for i, samples in enumerate(current["samples"]):
        value = metrics(samples)[0]
        if not value:
            continue
        keys = ("cpu", "workers", "ram")
        if i == 3:
            keys += ("gpu", "gpu_index")
        elif i >= 8:
            keys += ("volume",)
        recent = []
        for run in previous:
            if run["stopped"] or run["profile"] != current["profile"]:
                continue
            if any(
                k not in current["system"]
                or current["system"][k] != run["system"].get(k)
                for k in keys
            ):
                continue
            old = metrics(run["samples"][i])[0]
            if old:
                recent.append(old)
            if len(recent) == 5:
                break
        if len(recent) >= 3:
            base = median(recent)
            loss = (value - base if i == 7 else base - value) / base
            if loss >= 0.10:
                warnings[str(i)] = round(loss * 100, 1)
    return warnings


def remember(state, r):
    if r["stopped"]:
        return
    r["regressions"] = regressions(r, state["runs"])
    state["runs"] = [r] + state["runs"][:19]
    if any(scores(r, r)):
        state["references"].setdefault(r["profile"], r)
    save_state(state)


def required(mode):
    if mode == "All":
        return {"cpu", "gpu"}
    return {"gpu"} if mode == "GPU" else {"cpu"}


def stress(mode, seconds, limit, initial, on_sample):
    """Supervised CPU and RAM verification, with sensor loss treated as a stop."""
    start = time.monotonic()
    until = start + seconds
    counts = [0, 0, 0]
    reason = []
    rows = []
    need = required(mode)
    watched = need.intersection(initial)
    if any(initial[x] >= limit for x in watched):
        raise ValueError("Already at the temperature limit")
    if "gpu" in need:
        name = c.create_string_buffer(256)
        if not native.graphics(name, 0) or software(
            name.value.decode(errors="replace")
        ):
            raise ValueError(
                "A hardware OpenGL 4.3 renderer is required for GPU stress tests"
            )

    def worker(task):
        while not cancelled.is_set() and time.monotonic() < until:
            code = native.verify(task)
            if code != 1:
                reason.append(
                    "Allocation failed" if code < 0 else "Verification mismatch"
                )
                cancel()
                break
            counts[task] += 1

    def gpu():
        @NOTIFY
        def verified():
            counts[2] += 1

        result = native.verify_gpu(max(0, until - time.monotonic()), verified)
        if result != 1 or (not counts[2] and not cancelled.is_set()):
            reason.append(
                "GPU mismatch" if result == 0 else "Graphics verification unavailable"
            )
            cancel()

    threads = []
    if "gpu" in need:
        threads.append(threading.Thread(target=gpu))
    if mode in ("CPU", "Combined", "All"):
        threads += [
            threading.Thread(target=worker, args=(0,))
            for _ in range(system()["workers"])
        ]
    if mode in ("Memory", "Combined", "All"):
        threads.append(threading.Thread(target=worker, args=(1,)))
    try:
        for t in threads:
            t.start()
        while True:
            readings = temps()
            if watched.difference(readings) or any(
                readings[x] >= limit for x in need.intersection(readings)
            ):
                reason.append(
                    "Sensor lost"
                    if watched.difference(readings)
                    else "Temperature limit reached"
                )
                cancel()
            watched.update(need.intersection(readings))
            row = (
                round(time.monotonic() - start, 3),
                *counts,
                readings.get("cpu"),
                readings.get("gpu"),
            )
            rows.append(row)
            on_sample(row)
            if cancelled.is_set() or time.monotonic() >= until:
                break
            cancelled.wait(min(1, max(0, until - time.monotonic())))
    finally:
        if time.monotonic() < until:
            cancel()
        for t in threads:
            if t.ident is not None:
                t.join()
    state = (
        reason[0]
        if reason
        else "Stopped" if cancelled.is_set() else "No mismatch detected"
    )
    rows.append((round(time.monotonic() - start, 3), *counts, *rows[-1][-2:]))
    return state, rows


def render(height, preview, duration=15):
    times = []
    renderer = c.create_string_buffer(256)
    if not native.graphics(renderer, 0):
        raise ValueError("Orbit requires OpenGL 4.3 and EGL")

    @FRAME
    def receive(addr, ms, elapsed):
        if ms > 0:
            times.append(ms)
        if addr:
            preview(c.string_at(addr, 640 * 360 * 4), elapsed)

    result = native.orbit(height * 16 // 9, height, duration, receive)
    if result == 0:
        raise ValueError("Could not render Orbit. Check the graphics driver.")
    if result < 0 or not times:
        return "Stopped", []
    slow = sorted(times, reverse=True)[: math.ceil(len(times) * 0.01)]
    label = (
        "Software rendering   •   "
        if software(renderer.value.decode(errors="replace"))
        else ""
    )
    return (
        label
        + f"{1000*len(times)/sum(times):.1f} FPS   /   1% low {1000*len(slow)/sum(slow):.1f} FPS   /   "
        f"{sum(times)/len(times):.2f} ms"
    ), times


def read_reference(path):
    """Accept only consistent, completed suites with known units and medians."""
    if Path(path).stat().st_size > 100000:
        raise ValueError("Report too large")
    seen = set()
    samples = [[] for _ in NAMES]
    identity = None
    with open(path, encoding="utf-8-sig", newline="") as file:
        rows = csv.reader(file, strict=True)
        if next(rows, None) != HEADER:
            raise ValueError("Choose an original Pulse suite CSV from Results")
        for row in rows:
            if len(row) != len(HEADER) or row[10] not in ("Quick", "Extended"):
                raise ValueError("Invalid report layout")
            marker = (row[0], *row[9:])
            if identity and identity != marker:
                raise ValueError("Mixed runs")
            identity = marker
            i = NAMES.index(row[2])
            if i in seen or row[3] != UNITS[i] or row[1] != GROUPS[GROUP[i]]:
                raise ValueError("Unexpected test or unit")
            seen.add(i)
            if row[8] == "Unavailable":
                continue
            n = 3 if row[10] == "Extended" else 1
            values = list(map(float, row[4 : 5 + n]))
            if (
                row[8] != "OK"
                or any(not 0 < x <= 1e15 for x in values)
                or abs(median(values[1:]) - values[0]) > 0.00001
            ):
                raise ValueError("Incomplete run or invalid median")
            samples[i] = values[1:]
    if not identity:
        raise ValueError("No tests found")
    date, _, profile, cpu, gpu, _ = identity
    r = dict(
        date=date,
        profile=profile,
        system=dict(cpu=cpu, gpu=gpu),
        samples=samples,
        stopped=False,
    )
    if not any(scores(r, r)):
        raise ValueError("At least one component must be complete")
    return r
