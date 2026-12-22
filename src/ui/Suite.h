#pragma once

namespace ui {
namespace suite {
static const wchar_t *jobTips[] = {
    L"One worker counts double-precision escape iterations. Also measures a small FP32 matrix "
    L"multiply.",
    L"The same floating-point workload across the selected CPU workers.",
    L"Dependent XOR and shift operations. One completed xorshift32 step counts as one operation.",
    L"Direct3D 11 compute. Throughput includes dispatch and verified readback synchronization.",
    L"Stream a checksum across the working set using aligned integer loads.",
    L"Fill each partition with a changing byte pattern.",
    L"Copy from one array to another. Counts payload once and uses twice the selected memory.",
    L"Single-threaded dependent loads around a randomized cycle. Lower is better.",
    L"Read verified 4 MiB blocks at queue depth one. First writes a temporary test file.",
    L"Write 4 MiB blocks with Windows buffering disabled. Includes the final flush.",
    L"Random 4 KiB reads at the selected queue depth. First writes a temporary test file.",
    L"Random 4 KiB writes. Includes the final flush and verifies a sample outside the timer."};

static void choice(int id, int x, int y, int w, int h, const wchar_t *value, const wchar_t *hint) {
  if (busy)
    id = -1;
  bool active = id >= 0 && hover == id;
  box(x, y, w, h, active ? c.soft : c.raised, 7, active ? c.accent : c.line);
  txt(x + 11, y, w - 38, h, value, 14, id < 0 ? c.muted : c.ink, true);
  int u = x + w - 17, v = y + h / 2;
  if (id >= 0) {
    line(u - 4, v - 2, u, v + 2, c.muted);
    line(u, v + 2, u + 5, v - 3, c.muted);
  }
  target(id, x, y, w, h, hint);
}

static void check(int x, int y, bool on, bool partial = false) {
  box(x, y, 16, 16, on ? c.accent : c.raised, 4, on ? c.accent : c.muted);
  if (!on)
    return;
  if (partial)
    box(x + 3, y + 7, 10, 2, c.button);
  else
    for (int i = 0; i < 2; ++i) {
      line(x + 3, y + 7 + i, x + 7, y + 11 + i, c.button);
      line(x + 7, y + 11 + i, x + 14, y + 4 + i, c.button);
    }
}

static void summary(bool running) {
  panel(L, 110, M, 103);
  if (running) {
    txt(L + 20, 120, M - 310, 31, stopped() ? L"Stopping safely…" : message, 19, c.ink, true);
    txt(R - 270, 120, 250, 31,
        str(L"%d of %d samples    ·    %d%%", completed, total,
            total ? 100 * completed / total : 0),
        15, c.accent, true, DT_RIGHT);
    progress(L + 20, 159, M - 40, total ? (double)completed / total : 0, c.accent);
    txt(L + 20, 172, M - 270, 30,
        str(L"%ls    /    Pass %d of %d    /    %.1f s elapsed", profiles[plan.profile],
            passIndex + 1, plan.passes, now() - startTime),
        14, c.muted);
    if (active >= 0)
      txt(R - 230, 172, 210, 30, str(L"This test    %.1f s", now() - stepStart), 14, c.muted, false,
          DT_RIGHT);
    return;
  }

  choice(Profile, L + 19, 126, 177, 38, profiles[plan.profile],
         L"Choose a preset or restore the saved Custom profile.");
  int timed = 0;
  for (int i = 0; i < 8; ++i)
    if (selected(plan, i))
      ++timed;
  double writes = writeMiB(), seconds = timed * plan.seconds * plan.passes;
  auto item = [&](int j, const wchar_t *title, const wchar_t *value) {
    int w = (M - 226) / 4, x = L + 220 + w * j;
    line(x, 126, x, 165, c.line);
    txt(x + 18, 119, w - 25, 22, title, 13, c.muted);
    txt(x + 18, 140, w - 25, 28, value, 18, c.ink, true);
  };
  item(0, L"Tests selected", str(L"%d of %d", jobCount(), N));
  item(1, L"Total samples", str(L"%d", jobCount() * plan.passes));
  item(2, L"Timed windows", seconds > 0 ? str(L"%.1f s", seconds) : writes ? L"Drive only" : L"—");
  item(3, L"Estimated writes",
       writes >= 1024 ? str(L"%.2f GiB", writes / 1024) : str(L"%.2f MiB", writes));

  const wchar_t *note = writes ? L"Time excludes setup and disk I/O. Even read tests write a "
                                 L"temporary file. Repeated writes affect SSD wear."
                               : L"Time excludes warm-up and setup. Close background apps and use "
                                 L"the same power plan for comparisons.";
  COLORREF tone = c.muted;
  if (busy)
    note = L"Configuration is locked while another test is active.";
  else if (!jobCount()) {
    note = L"Choose at least one test to run.";
    tone = c.warn;
  } else if (writes && sys.freeBytes < (unsigned long long)(plan.blocks * 4 + 32) * MiB) {
    note = L"Storage needs more space or an accessible folder. Select a different location or a "
           L"smaller file.";
    tone = c.warn;
  } else if (selected(plan, 3) && !sys.adapter) {
    note = L"No hardware graphics adapter detected. Shader compute will be unavailable.";
    tone = c.warn;
  } else if (samples && readings[samples - 1].cpu >= 20) {
    note = L"Background CPU usage is at least 20%. Close other applications for more repeatable "
           L"measurements.";
    tone = c.warn;
  } else if (stopped() && pending.elapsed > 0 && !wcsncmp(message, L"Cancelled", 9)) {
    note = L"Last run cancelled. Partial measurements were discarded.";
    tone = c.warn;
  } else if (missing) {
    for (int i = 0; i < N; ++i)
      if (engineDetails.reason[i][0]) {
        note = str(L"Last run   /   %ls   ·   %ls", jobs[i], engineDetails.reason[i]);
        tone = c.warn;
        break;
      }
  }
  dot(L + 25, 189, 3, tone == c.muted ? c.accent : tone);
  txt(L + 39, 173, M - 58, 32, note, 14, tone);
}

static void workloads(int y, int width, int height, bool running) {
  int x = L + 18, right = L + width - 18;
  panel(L, y, width, height);
  txt(x, y + 9, width - 180, 35, L"Workloads", 18, c.ink, true);
  txt(right - 160, y + 9, 160, 35, running ? L"Latest sample" : L"Measurement", 14, c.muted, true,
      DT_RIGHT);
  int first = y + 49, space = height - 61, divider = x + 146;
  for (int g = 0; g < 4; ++g) {
    int start = beginAt[g], end = beginAt[g + 1];
    int top = first + start * space / N, bottom = first + end * space / N;
    line(x, top, right, top, c.line);
    int enabled = 0;
    for (int i = start; i < end; ++i)
      if (selected(plan, i))
        ++enabled;
    int category = busy ? -1 : Group + g;
    if (category >= 0 && hover == category)
      box(x - 6, top + 3, divider - x + 1, bottom - top - 6, c.raised, 6);
    int mid = (top + bottom) / 2;
    icon(x + 3, mid - 11, 10 + g, enabled ? c.accent : c.muted);
    txt(x + 35, top, 84, bottom - top, groups[g], 15, enabled ? c.ink : c.muted, true);
    check(x + 119, mid - 8, enabled > 0, enabled < end - start);
    target(category, x - 5, top + 3, divider - x, bottom - top - 6,
           str(L"Toggle all %ls tests", groups[g]));
    line(divider, top + 6, divider, bottom - 6, c.line);

    for (int i = start; i < end; ++i) {
      int a = first + i * space / N, b = first + (i + 1) * space / N, rx = divider + 9;
      int id = busy ? -1 : Tests + i;
      bool on = selected(plan, i), current = running && i == active;
      int n = running ? pending.count[i] : 0;
      if (current || (id >= 0 && hover == id))
        box(rx, a + 2, right - rx + 7, b - a - 4, current ? c.soft : c.raised, 6);
      check(rx + 7, (a + b) / 2 - 8, on);
      txt(rx + 34, a, right - rx - 149, b - a, jobs[i], 14,
          current ? c.accent
          : on    ? c.ink
                  : c.muted,
          current);
      const wchar_t *detail = units[i];
      COLORREF shade = c.muted;
      if (running) {
        if (!on)
          detail = L"Skipped";
        else if (current) {
          detail = L"Measuring…";
          shade = c.accent;
        } else if (n) {
          detail = val(pending.sample[i][n - 1], str(L" %ls", units[i]));
          shade = c.good;
        } else
          detail = L"—";
      }
      txt(right - 115, a, 115, b - a, detail, 13, shade, current, DT_RIGHT);
      if (running && on) {
        // Completed valid samples are discrete. Never imply a timed percentage
        // for physical I/O or unknown setup time.
        int width = right - rx - 7;
        box(rx + 7, b - 5, width, 2, c.line);
        box(rx + 7, b - 5, width * n / plan.passes, 2, n == plan.passes ? c.good : c.accent);
      }
      target(id, rx, a + 2, right - rx + 7, b - a - 4, jobTips[i]);
    }
  }
}

static void parameters(int x, int y, int w, int h) {
  panel(x, y, w, h);
  x += 18;
  w -= 36;
  txt(x, y + 9, w, 35, L"Test parameters", 18, c.ink, true);
  line(x, y + 49, x + w, y + 49, c.line);
  const wchar_t *names[] = {L"Samples per test", L"Time per sample", L"CPU threads",
                            L"Memory per array", L"Memory threads",  L"Random queue depth",
                            L"Test file size"};
  const wchar_t *values[] = {str(L"%d", plan.passes),        str(L"%g s", plan.seconds),
                             str(L"%d", plan.threads),       str(L"%d MiB", plan.memoryMiB),
                             str(L"%d", plan.memoryThreads), str(L"%d", plan.queueDepth),
                             str(L"%d MiB", 4 * plan.blocks)};
  const wchar_t *tips[] = {
      L"Repeat the entire selection. Three or more passes help reveal variation.",
      L"Target CPU, shader and memory duration per pass. Storage uses a fixed file size.",
      L"Worker count for multi-threaded and integer tests. Single-thread always uses one.",
      L"Total across threads. Copy requires two arrays. Legacy uses the original kernel.",
      L"Workers sharing the bandwidth test. Access latency always uses one thread.",
      L"Maximum in-flight 4 KiB requests. Sequential tests use a queue depth of one.",
      L"One temporary file per pass, including for read-only selections."};
  int space = h - 60;
  for (int i = 0; i < 7; ++i) {
    int a = y + 54 + i * space / 10, b = y + 54 + (i + 1) * space / 10;
    txt(x, a, w - 132, b - a, names[i], 14, c.ink);
    choice(Param + i, x + w - 116, (a + b) / 2 - 15, 116, 31, values[i], tips[i]);
  }
  int sep = y + 54 + 7 * space / 10 + 5;
  line(x, sep, x + w, sep, c.line);
  int row = (y + h - sep - 34) / 2;
  txt(x, sep + 5, 64, row, L"GPU", 14, c.muted, true);
  choice(gpuCount ? Gpu : -1, x + 65, sep + 5 + row / 2 - 15, w - 65, 31, sys.gpu, sys.gpu);
  txt(x, sep + 5 + row, 64, row, L"Folder", 14, c.muted, true);
  choice(Folder, x + 65, sep + 5 + row + row / 2 - 15, w - 65, 31, sys.location,
         str(L"%ls   /   %ls", sys.location, sys.volume));
  txt(x, y + h - 30, w, 23, L"Editing parameters saves a Custom profile.", 13, c.muted);
}
} // namespace suite

static void suitePage() {
  bool running = busy && !testing && !rendering;
  int top = 228, height = H - top - 25, second = M * 39 / 100;
  suite::summary(running);
  suite::workloads(top, M - second - 15, height, running);
  suite::parameters(R - second, top, second, height);
}
} // namespace ui
