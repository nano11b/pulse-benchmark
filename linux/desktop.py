"""GTK desktop shell. Timed work runs off the GTK event thread."""

import csv
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import threading

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, GdkPixbuf, GLib, Gtk

import suite as s

COLORS = ("#bcf86e", "#79d7e6", "#c5a7fa", "#ffc187")


def box(vertical=False, gap=10, name=None):
    b = Gtk.Box(
        orientation=(
            Gtk.Orientation.VERTICAL if vertical else Gtk.Orientation.HORIZONTAL
        ),
        spacing=gap,
    )
    if name:
        b.set_name(name)
    return b


def put(parent, child, expand=False):
    parent.pack_start(child, expand, expand, 0)
    return child


def label(text="", style=None, align=0):
    l = Gtk.Label(label=text, xalign=align)
    l.set_selectable(False)
    if style:
        l.set_name(style)
    l.set_ellipsize(3)
    l.set_width_chars(2)
    return l


def button(title, func, style=None):
    b = Gtk.Button(label=title)
    if style:
        b.set_name(style)
    b.connect("clicked", lambda _: func())
    return b


def choice(items):
    c = Gtk.ComboBoxText()
    for text in items:
        c.append_text(text)
    c.set_active(0)
    return c


def card():
    return box(True, 9, "panel")


def error_text(exc):
    return str(exc).replace("\n", " ")[:260]


class App:
    def __init__(self):
        self.win = Gtk.Window(title="Pulse 3.2   /   Debian")
        self.win.set_default_size(1056, 780)
        self.win.set_icon_from_file(str(s.ROOT / "icon.svg"))
        self.win.connect("delete-event", self.closing)
        self.win.connect("destroy", lambda *_: Gtk.main_quit())
        self.win.connect("key-press-event", self.key)
        self.busy = self.quitting = False
        self.info = s.system()
        self.state = s.history()
        self.last = self.state["runs"][0] if self.state["runs"] else None
        self.folder = Path.home()
        self.inputs = []
        self.actions = {}
        self.orbit_frames = []
        self.load_rows = []
        self.tab = 0
        self.cloud = shutil.which("pulse-cloud")
        self.window = box(True, 0)
        self.win.add(self.window)
        bar = put(self.window, box(gap=5))
        bar.set_border_width(10)
        put(
            bar,
            Gtk.Image.new_from_pixbuf(
                GdkPixbuf.Pixbuf.new_from_file_at_scale(
                    str(s.ROOT / "icon.svg"), 36, 36, True
                )
            ),
        )
        brand = put(bar, label("Pulse", "brand"))
        brand.set_size_request(85, -1)
        self.switching = False
        self.tabs = []
        for i, text in enumerate(
            ["Overview", "Results", "History", "Orbit", "Stress", "System"]
        ):
            b = put(bar, Gtk.ToggleButton(label=text))
            b.set_name("nav")
            b.connect(
                "clicked",
                lambda _, index=i: self.show(index) if not self.switching else None,
            )
            self.tabs.append(b)
        put(bar, box(), True)
        self.export_btn = put(bar, button("Export", self.export))
        put(self.window, Gtk.Separator())
        scroller = put(self.window, Gtk.ScrolledWindow(), True)
        self.stack = Gtk.Stack()
        self.stack.set_hhomogeneous(False)
        self.stack.set_vhomogeneous(False)
        self.stack.set_border_width(18)
        scroller.add(self.stack)
        for i, fn in enumerate(
            [
                self.overview,
                self.results,
                self.history,
                self.orbit,
                self.stress,
                self.system,
            ]
        ):
            page = box(True, 12)
            self.stack.add_named(page, str(i))
            fn(page)
        foot = put(self.window, box())
        foot.set_border_width(10)
        self.status = put(
            foot,
            label(
                "Ready   /   All measurements stay local unless you upload them.", "dim"
            ),
            True,
        )
        version = put(foot, label("DEBIAN   •   3.2", "accent", 1))
        version.set_size_request(150, -1)
        self.update_history()
        self.win.show_all()
        self.show(0)
        self.refresh()
        GLib.timeout_add(1000, self.refresh)
        if os.getenv("PULSE_AUTO_UPDATE") == "1" and self.cloud:
            self.cloud_action("update")

    def show(self, i):
        self.switching = True
        self.tab = i
        for k, b in enumerate(self.tabs):
            b.set_active(i == k)
        self.switching = False
        self.stack.set_visible_child_name(str(i))
        self.export_btn.set_sensitive(i not in (2, 5))

    def key(self, _, event):
        if event.keyval == Gdk.KEY_Escape and self.busy:
            s.cancel()

    def closing(self, *args):
        if self.busy:
            self.quitting = True
            s.cancel()
            return True
        return False

    def tell(self, msg):
        self.status.set_text(msg)
        self.status.set_tooltip_text(msg)

    def confirm(self, title, description):
        d = Gtk.MessageDialog(
            transient_for=self.win,
            modal=True,
            message_type=Gtk.MessageType.WARNING,
            buttons=Gtk.ButtonsType.OK_CANCEL,
            text=title,
        )
        d.format_secondary_text(description)
        r = d.run()
        d.destroy()
        return r == Gtk.ResponseType.OK

    def start(self, tab, work, done):
        if self.busy:
            s.cancel()
            self.tell("Stopping after this batch…")
            return
        s.reset()
        self.busy = True
        for w in self.inputs:
            w.set_sensitive(False)
        for b, _ in self.actions.values():
            b.set_label("Stop")
        self.tell("Running   /   Press Esc to stop")

        def finish(result, error):
            self.busy = False
            for w in self.inputs:
                w.set_sensitive(True)
            for b, text in self.actions.values():
                b.set_label(text)
            if error:
                self.tell(error)
            else:
                done(result)
            if self.quitting:
                self.win.destroy()

        def runner():
            try:
                value = work()
                GLib.idle_add(finish, value, None)
            except Exception as exc:
                GLib.idle_add(finish, None, error_text(exc))

        threading.Thread(target=runner, daemon=True).start()

    def action(self, b, tab, text, fn):
        self.actions[tab] = (put(b, button(text, fn, "run")), text)

    def overview(self, page):
        hero = put(page, box(gap=16, name="band"))
        left = put(hero, box(True, 10), True)
        put(left, label("PERFORMANCE SUITE     /     LINUX x86_64", "accent"))
        self.head = put(left, label("Ready to benchmark", "title"))
        self.hint = put(
            left,
            label(
                "12 tests   •   1 second per compute test   •   128 MiB temporary file",
                "dim",
            ),
        )
        right = put(hero, box(True, 9))
        self.action(right, 0, "Run benchmark", self.benchmark)
        self.profile = put(right, choice(["Quick", "Extended"]))
        self.inputs.append(self.profile)
        self.profile.connect("changed", lambda *_: self.summary())
        self.progress = put(page, Gtk.ProgressBar())
        bar = put(page, box())
        put(bar, label("Hardware tests", "sub"), True)
        self.change = put(bar, button("Storage folder…", self.choose))
        self.inputs.append(self.change)
        grid = put(
            page, Gtk.Grid(column_homogeneous=True, column_spacing=14, row_spacing=14)
        )
        self.toggles = []
        self.values = []
        self.descriptions = []
        for g, group in enumerate(s.GROUPS):
            b = card()
            grid.attach(b, g % 2, g // 2, 1, 1)
            row = put(b, box())
            title = put(row, label("", "sub"), True)
            title.set_markup(f'<span foreground="{COLORS[g]}">◆</span>   {group}')
            toggle = put(row, Gtk.ToggleButton(label="On"))
            toggle.set_active(True)
            toggle.set_name("on")
            toggle.connect("toggled", self.toggle)
            self.inputs.append(toggle)
            self.toggles.append(toggle)
            self.descriptions.append(put(b, label("", "dim")))
            put(b, Gtk.Separator())
            cells = put(
                b, Gtk.Grid(column_homogeneous=True, row_spacing=9, column_spacing=12)
            )
            for j, i in enumerate(k for k in range(12) if s.GROUP[k] == g):
                cell = box(True, 2)
                cells.attach(cell, j % 2, j // 2, 1, 1)
                put(cell, label(s.NAMES[i], "small"))
                self.values.append(put(cell, label("—", "accent")))
            if g == 1:
                put(b, label("OpenGL 4.3   /   EGL", "dim"))
                put(b, label("Software rendering is excluded by default.", "small"))
        self.descriptions[0].set_text(self.info["cpu"])
        self.descriptions[1].set_text("Detected when the graphics test runs")
        self.descriptions[2].set_text(self.info["ram"] + "   /   64 MiB blocks")
        self.storage_label()
        self.summary()

    def toggle(self, b):
        b.set_label("On" if b.get_active() else "Off")
        b.set_name("on" if b.get_active() else "off")
        self.summary()

    def summary(self):
        n = sum(self.toggles[g].get_active() for g in s.GROUP)
        text = (
            "3 passes   •   2 s samples   •   512 MiB file per pass"
            if self.profile.get_active()
            else "1 pass   •   1 s samples   •   128 MiB temporary file"
        )
        if not self.toggles[3].get_active():
            text = text.rsplit("   •", 1)[0]
        self.hint.set_text(f"{n} tests   •   {text}")
        self.actions[0][0].set_sensitive(n > 0 or self.busy)

    def storage_label(self):
        try:
            desc = f"{self.folder}   /   {shutil.disk_usage(self.folder).free/2**30:.1f} GiB free"
        except OSError:
            desc = "Folder unavailable"
        self.descriptions[3].set_text(desc)
        self.descriptions[3].set_tooltip_text(desc)

    def choose(self):
        d = Gtk.FileChooserDialog(
            title="Select test directory",
            transient_for=self.win,
            action=Gtk.FileChooserAction.SELECT_FOLDER,
        )
        d.add_buttons("Cancel", Gtk.ResponseType.CANCEL, "Select", Gtk.ResponseType.OK)
        d.set_current_folder(str(self.folder))
        if d.run() == Gtk.ResponseType.OK:
            self.folder = Path(d.get_filename())
            self.storage_label()
        d.destroy()

    def benchmark(self):
        if self.busy:
            s.cancel()
            return
        groups = [s.KEYS[i] for i, b in enumerate(self.toggles) if b.get_active()]
        extended = bool(self.profile.get_active())
        self.progress.set_fraction(0)
        for i, l in enumerate(self.values):
            l.set_text("Pending" if s.KEYS[s.GROUP[i]] in groups else "Skipped")
            l.set_tooltip_text(None)

        def step(done, total, i, v, error):
            self.progress.set_fraction(done / total)
            self.head.set_text(s.NAMES[i])
            self.values[i].set_text(
                f"{v:,.2f}  {s.UNITS[i]}"
                if v
                else "Running…" if error == "Running" else "Unavailable"
            )
            self.values[i].set_tooltip_text(error or None)

        def finish(r):
            self.last = r
            self.descriptions[1].set_text(r["system"]["gpu"])
            self.head.set_text("Stopped" if r["stopped"] else "Run complete")
            for i, values in enumerate(r["samples"]):
                v, _ = s.metrics(values)
                self.values[i].set_text(
                    "Unavailable"
                    if str(i) in r["errors"]
                    else (
                        f"{v:,.2f}  {s.UNITS[i]}"
                        if v
                        else "Stopped" if s.KEYS[s.GROUP[i]] in groups else "Skipped"
                    )
                )
            self.tell(
                "Stopped"
                if r["stopped"]
                else f"{len(r['errors'])} unavailable   /   Open Results to review measurements."
            )
            try:
                s.remember(self.state, r)
            except OSError as e:
                self.tell("Could not save history: " + str(e))
            self.update_history()

        self.start(
            0,
            lambda: s.run(
                groups, extended, self.folder, lambda *a: GLib.idle_add(step, *a)
            ),
            finish,
        )

    def results(self, page):
        put(page, label("Benchmark results", "title"))
        self.result_info = put(
            page, label("Run a suite to see the measurements.", "dim")
        )
        table = put(page, Gtk.Grid(column_spacing=9, row_spacing=12))
        table.set_name("table")
        self.cells = []
        for j, name in enumerate(
            ["TEST", "UNIT", "PASS 1", "PASS 2", "PASS 3", "MEDIAN", "SPREAD", "POINTS"]
        ):
            l = label(name, "small", 0 if j < 2 else 1)
            l.set_size_request((168, 100, 85, 85, 85, 91, 79, 77)[j], -1)
            l.set_hexpand(True)
            table.attach(l, j, 0, 1, 1)
        for i, name in enumerate(s.NAMES):
            row = []
            for j in range(8):
                l = label(
                    name if j == 0 else s.UNITS[i] if j == 1 else "—",
                    "dim" if j == 1 else None,
                    0 if j < 2 else 1,
                )
                table.attach(l, j, i + 1, 1, 1)
                row.append(l)
            self.cells.append(row)
        put(
            page,
            label(
                "Spread = range / median. Over 10% is highlighted. Lower memory latency is better.",
                "dim",
            ),
        )
        self.result_error = put(page, label("", "warning"))
        row = put(page, box())
        self.inputs.append(put(row, button("Save PDF…", lambda: self.export(True))))
        self.ref_btn = put(row, button("Use as reference", self.pin))
        self.inputs.append(self.ref_btn)
        self.inputs.append(put(row, button("Import reference…", self.import_reference)))
        self.upload = put(
            row, button("Upload medians…", lambda: self.cloud_action("upload"))
        )
        self.inputs.append(self.upload)
        put(
            row,
            label("Private service required for upload.", "dim"),
            True,
        )

    def show_results(self, r):
        if not r:
            return
        self.last = r
        base = self.state["references"].get(r["profile"])
        scores = s.scores(r, base)
        score = f"{scores[4]:.0f} overall" if scores[4] else "No overall score"
        if base:
            self.result_info.set_tooltip_text(
                base["system"]["cpu"] + " / " + base["system"]["gpu"]
            )
        self.result_info.set_text(
            f"{r['date']}    /    {r['profile']}    /    {score}    /    Reference   "
            + (base["date"] if base else "None")
        )
        for i, samples in enumerate(r["samples"]):
            mid, spread = s.metrics(samples)
            ref = s.metrics(base["samples"][i])[0] if base else None
            for j in range(3):
                v = samples[j] if j < len(samples) else None
                self.cells[i][2 + j].set_text(f"{v:.2f}" if v else "—")
            self.cells[i][5].set_text(f"{mid:.2f}" if mid else "—")
            loss = r.get("regressions", {}).get(str(i))
            self.cells[i][5].set_name("warning" if loss else "accent")
            self.cells[i][5].set_tooltip_text(
                f"{loss}% {'higher' if i==7 else 'lower'} than recent comparable runs"
                if loss
                else None
            )
            self.cells[i][6].set_text(f"{spread:.1f}%" if spread is not None else "—")
            self.cells[i][6].set_name("warning" if (spread or 0) > 10 else "dim")
            pts = (
                1000 * (ref / mid if i == 7 else mid / ref)
                if mid and ref and scores[s.GROUP[i]]
                else 0
            )
            self.cells[i][7].set_text(f"{pts:.0f}" if pts else "—")
            self.cells[i][7].set_name("accent")
        warnings = r.get("regressions", {})
        self.result_error.set_text(
            "Stopped early"
            if r["stopped"]
            else "   /   ".join(
                (
                    [
                        f"{len(warnings)} possible regressions. Hover over highlighted medians for details."
                    ]
                    if warnings
                    else []
                )
                + list(dict.fromkeys(r["errors"].values()))
            )
        )

    def history(self, page):
        top = put(page, box())
        put(top, label("Run history", "title"), True)
        self.inputs.append(
            put(top, button("Sync history…", lambda: self.cloud_action("sync")))
        )
        put(
            page,
            label(
                "Each component counts equally. Scores are relative to your saved profile reference of 1,000.",
                "dim",
            ),
        )
        self.records = put(page, box(True, 8))

    def import_reference(self):
        d = Gtk.FileChooserDialog(
            title="Import reference suite CSV",
            transient_for=self.win,
            action=Gtk.FileChooserAction.OPEN,
        )
        d.add_buttons("Cancel", Gtk.ResponseType.CANCEL, "Open", Gtk.ResponseType.OK)
        try:
            if d.run() == Gtk.ResponseType.OK:
                reference = s.read_reference(d.get_filename())
                profile = reference["profile"]
                sname = reference["system"]["cpu"]
                if not self.confirm(
                    f"Replace {profile} reference?",
                    f"{sname}   /   {reference['date']}\nCompare like systems. Drivers and graphics APIs affect results.",
                ):
                    return
                self.state["references"][profile] = reference
                s.save_state(self.state)
                self.update_history()
                self.tell(f"{profile} reference loaded")
        except (OSError, ValueError, csv.Error) as exc:
            self.tell(error_text(exc))
        finally:
            d.destroy()

    def pin(self):
        if self.last and any(s.scores(self.last, self.last)):
            self.state["references"][self.last["profile"]] = self.last
            try:
                s.save_state(self.state)
                self.tell("Reference saved")
            except OSError as exc:
                self.tell(error_text(exc))
            self.update_history()
        else:
            self.tell("Complete one full component first.")

    def update_history(self):
        self.show_results(self.last)
        for w in self.records.get_children():
            self.records.remove(w)
        if not self.state["runs"]:
            put(self.records, label("Completed runs will appear here.", "accent"))
        for r in self.state["runs"]:

            def view(report=r):
                self.show_results(report)
                self.show(1)

            row = put(self.records, box(name="panel"))
            scores = s.scores(r, self.state["references"].get(r["profile"]))
            text = "    ".join(
                f"{k} {v:.0f}"
                for k, v in zip(("CPU", "GPU", "RAM", "Disk", "All"), scores)
                if v
            )
            put(
                row,
                label(f"{r['date']}   /   {r['profile']}        {text}", "dim"),
                True,
            )
            put(row, button("View", view))
        self.records.show_all()

    def orbit(self, page):
        put(page, label("Orbit   /   3D graphics", "title"))
        put(
            page,
            label(
                "Native OpenGL   •   1 s warm-up   •   15 s capture   •   640 × 360 preview",
                "dim",
            ),
        )
        self.preview = put(
            page,
            Gtk.Image.new_from_pixbuf(
                GdkPixbuf.Pixbuf.new_from_file_at_scale(
                    str(
                        s.ROOT / "orbit.png"
                        if (s.ROOT / "orbit.png").exists()
                        else s.ROOT.parent / "docs" / "orbit.png"
                    ),
                    640,
                    360,
                    True,
                )
            ),
        )
        self.preview.set_size_request(640, 360)
        self.orbit_text = put(
            page,
            label(
                "Average FPS, 1% lows and frame times appear after the run.", "accent"
            ),
        )
        row = put(page, box())
        self.size = put(row, choice(["720p", "1080p", "1440p", "4K UHD"]))
        self.inputs.append(self.size)
        self.action(row, 3, "Run Orbit", self.run_orbit)

    def run_orbit(self):
        height = (720, 1080, 1440, 2160)[self.size.get_active()]

        def draw(pixels, elapsed):
            self.preview.set_from_pixbuf(
                GdkPixbuf.Pixbuf.new_from_bytes(
                    GLib.Bytes.new(pixels),
                    GdkPixbuf.Colorspace.RGB,
                    True,
                    8,
                    640,
                    360,
                    2560,
                )
            )
            self.orbit_text.set_text(f"{height}p   /   {elapsed:.1f} of 15 s")

        def finish(result):
            text, self.orbit_frames = result
            self.orbit_text.set_text(text)
            self.tell(text)

        self.start(
            3, lambda: s.render(height, lambda *a: GLib.idle_add(draw, *a)), finish
        )

    def stress(self, page):
        put(page, label("Stress & stability", "title"))
        put(
            page,
            label(
                "Combined checks CPU and memory. All adds GPU verification with rotating readbacks.",
                "dim",
            ),
        )
        c = put(page, card())
        row = put(c, box())
        self.mode = put(row, choice(["CPU", "Memory", "Combined", "GPU", "All"]))
        self.seconds = put(
            row, choice(["15 seconds", "1 minute", "5 minutes", "15 minutes"])
        )
        self.limit = put(
            row, choice(["85 °C", "90 °C", "95 °C", "70 °C", "75 °C", "80 °C"])
        )
        self.inputs.extend([self.mode, self.seconds, self.limit])
        self.action(row, 4, "Start stress test", self.start_load)
        self.thermals = put(c, label("Checking sensors…", "warning"))
        self.load_bar = put(c, Gtk.ProgressBar())
        self.count = put(c, label("Ready for a supervised test", "value"))
        put(
            c,
            label(
                "Stay present. Esc stops the test. A completed run cannot rule out faults.",
                "dim",
            ),
        )
        put(
            c,
            label(
                "Memory uses CPU readings. The GPU test uses GPU readings. There is no DIMM temperature cutoff.",
                "dim",
            ),
        )

    def start_load(self):
        if self.busy:
            s.cancel()
            return
        initial = s.temps()
        if s.required(self.mode.get_active_text()).difference(
            initial
        ) and not self.confirm(
            "Missing temperature readings",
            "Automatic thermal protection is incomplete. Continue only if monitoring temperatures independently.",
        ):
            return
        seconds = (15, 60, 300, 900)[self.seconds.get_active()]
        limit = int(self.limit.get_active_text()[:2])
        mode = self.mode.get_active_text()

        def show(row):
            self.count.set_text(
                f"{row[0]:.1f} s     /     {row[1]} CPU batches     /     {row[2]} RAM passes   /   {row[3]} GPU batches"
            )
            self.load_bar.set_fraction(min(1, row[0] / seconds))

        def finish(result):
            text, self.load_rows = result
            show(self.load_rows[-1])
            self.tell(text)

        self.start(
            4,
            lambda: s.stress(
                mode, seconds, limit, initial, lambda p: GLib.idle_add(show, p)
            ),
            finish,
        )

    def system(self, page):
        put(page, label("System & live usage", "title"))
        panel = put(page, card())
        for k in ("cpu", "board", "ram", "kernel", "workers"):
            put(panel, label(k.upper() + "    /    " + str(self.info[k])))
        row = put(panel, box())
        put(row, Gtk.Label(label="GPU    /    New runs"))
        self.gpu = put(row, choice(["System default"] + s.gpu_names()), True)
        self.gpu.set_active(s.gpu_index + 1)
        self.gpu.connect("changed", lambda combo: s.select_gpu(combo.get_active() - 1))
        self.inputs.append(self.gpu)
        self.inputs.append(put(row, button("SMART health", self.health)))
        self.usage = put(panel, label("Sampling…", "accent"))
        self.cpu = put(panel, Gtk.ProgressBar())
        self.mem = put(panel, Gtk.ProgressBar())
        self.previous = None
        c = put(page, card())
        put(c, label("Updates & private results", "sub"))
        put(
            c,
            label(
                "Automatic downloads require PULSE_AUTO_UPDATE=1, a configured service and a trusted signing key.",
                "dim",
            ),
        )
        self.update_status = put(
            c,
            label(
                "Offline by default. Result uploads always require a separate action.",
                "dim",
            ),
        )
        row = put(c, box())
        for cmd, text in [
            ("check", "Check for updates"),
            ("update", "Download verified update"),
            ("install", "Open installer…"),
        ]:
            put(row, button(text, lambda what=cmd: self.cloud_action(what)))

    def refresh(self):
        m = {
            k.split(":")[0]: int(k.split()[1])
            for k in s.read("/proc/meminfo").splitlines()
            if k.startswith(("MemTotal:", "MemAvailable:"))
        }
        values = list(map(int, s.read("/proc/stat").splitlines()[0].split()[1:9]))
        total, idle = sum(values), sum(values[3:5])
        if self.previous:
            cpu = max(
                0,
                min(
                    1, 1 - (idle - self.previous[1]) / max(1, total - self.previous[0])
                ),
            )
            ram = 1 - m["MemAvailable"] / m["MemTotal"]
            self.usage.set_text(
                f"CPU   {cpu:.1%}      /      Physical memory   {ram:.1%}"
            )
            self.cpu.set_fraction(cpu)
            self.mem.set_fraction(ram)
        self.previous = total, idle
        temps = s.temps()
        self.thermals.set_text(
            "    /    ".join(
                key.upper()
                + "   "
                + (f"{temps[key]:.1f} °C" if key in temps else "No reading")
                for key in ("cpu", "gpu")
            )
        )
        return True

    def cloud_action(self, cmd):
        if not self.cloud or not os.getenv("PULSE_URL"):
            self.tell("Cloud service not configured. See the Cloud setup guide.")
            return
        report = self.last
        if cmd == "sync":
            if not self.confirm(
                "Sync private history?",
                f"Send up to 20 saved runs to {os.getenv('PULSE_URL')} and download private summaries? Includes local timestamps, profiles, platform, version and medians. Device names and paths stay local. Nothing is posted to the leaderboard.",
            ):
                return
            self.tell("Syncing private history…")
        if cmd == "upload":
            if not report or report["stopped"]:
                self.tell("Select a completed run first.")
                return
            if not self.confirm(
                "Upload these results?",
                f"Send profile, platform, app version and test medians to {os.getenv('PULSE_URL')}? No device names or file paths are included.",
            ):
                return

        def show_status(text):
            self.tell(text)
            self.update_status.set_text(text)
            if (
                cmd == "update"
                and text.startswith("Verified update:")
                and not self.busy
            ):
                if self.confirm(
                    "Open the Debian package installer?",
                    text + "\nYour package manager will ask before installing.",
                ):
                    self.cloud_action("install")

        def execute():
            with tempfile.TemporaryDirectory() as d:
                args = [self.cloud, cmd]
                if cmd == "upload":
                    path = Path(d) / "report.csv"
                    s.export(report, path)
                    args.append(str(path))
                try:
                    p = subprocess.run(
                        args, capture_output=True, text=True, timeout=100
                    )
                    text = (p.stdout if not p.returncode else p.stderr).strip()
                except (OSError, subprocess.TimeoutExpired) as e:
                    text = error_text(e)
                GLib.idle_add(show_status, text)

        threading.Thread(target=execute, daemon=True).start()

    def health(self):
        if not self.cloud:
            self.tell("Install pulse-cloud to read drive health.")
            return

        def show(text):
            d = Gtk.MessageDialog(
                transient_for=self.win,
                modal=True,
                buttons=Gtk.ButtonsType.CLOSE,
                text="Drive health",
            )
            d.format_secondary_text(text)
            self.tell("SMART scan finished")
            d.run()
            d.destroy()

        def scan():
            try:
                p = subprocess.run(
                    [self.cloud, "health"], capture_output=True, text=True, timeout=35
                )
                text = (p.stdout or p.stderr).strip()
            except (OSError, subprocess.TimeoutExpired) as e:
                text = error_text(e)
            GLib.idle_add(show, text)

        self.tell("Reading SMART data…")
        threading.Thread(target=scan, daemon=True).start()

    def export(self, pdf=False):
        tab = self.tab
        if self.busy or not (
            self.orbit_frames if tab == 3 else self.load_rows if tab == 4 else self.last
        ):
            self.tell("Finish a test first.")
            return
        if pdf and (not self.cloud or self.last["stopped"]):
            self.tell("PDF needs a complete suite and pulse-cloud.")
            return
        d = Gtk.FileChooserDialog(
            title="Export measurements",
            transient_for=self.win,
            action=Gtk.FileChooserAction.SAVE,
        )
        d.add_buttons("Cancel", Gtk.ResponseType.CANCEL, "Save", Gtk.ResponseType.OK)
        d.set_do_overwrite_confirmation(True)
        d.set_current_name(
            "Pulse-results.pdf"
            if pdf
            else {3: "Pulse-Orbit.csv", 4: "Pulse-Stress.csv"}.get(
                tab, "Pulse-results.csv"
            )
        )
        try:
            if d.run() == Gtk.ResponseType.OK:
                path = d.get_filename()
                if pdf:
                    with tempfile.TemporaryDirectory() as folder:
                        source = Path(folder) / "measurements.csv"
                        s.export(self.last, source)
                        p = subprocess.run(
                            [self.cloud, "pdf", str(source), path],
                            capture_output=True,
                            text=True,
                        )
                        if p.returncode:
                            self.tell(p.stderr.strip() or "Cannot save PDF")
                            return
                elif tab in (3, 4):
                    with open(path, "w", newline="") as f:
                        w = csv.writer(f)
                        if tab == 3:
                            w.writerow(["Frame", "Frame_ms"])
                            w.writerows(enumerate(self.orbit_frames, 1))
                        else:
                            w.writerow(
                                [
                                    "Seconds",
                                    "CPU_batches",
                                    "RAM_passes",
                                    "GPU_batches",
                                    "CPU_C",
                                    "GPU_C",
                                ]
                            )
                            w.writerows(self.load_rows)
                else:
                    s.export(self.last, path)
                self.tell("Saved " + path)
        except OSError as exc:
            self.tell(error_text(exc))
        finally:
            d.destroy()


def launch():
    css = Gtk.CssProvider()
    css.load_from_path(str(s.ROOT / "style.css"))
    Gtk.StyleContext.add_provider_for_screen(
        Gdk.Screen.get_default(), css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
    )
    app = App()
    Gtk.main()
