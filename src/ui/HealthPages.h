#pragma once
namespace ui {
struct MetricInfo {
  double Reading::*field;
  const wchar_t *label, *unit, *description;
  double scale;
};
static const MetricInfo metrics[] = {
    {&Reading::cpu, L"Processor", L"%", L"Total logical processor utilization", 100},
    {&Reading::ram, L"Memory", L"%", L"Usable physical RAM in use", 100},
    {&Reading::gpuLoad, L"Graphics", L"%", L"Highest GPU Core load across LHM devices", 100},
    {&Reading::cpuC, L"CPU temp", L"°C", L"Hottest valid CPU temperature, rounded up", 100},
    {&Reading::gpuC, L"GPU temp", L"°C", L"Hottest valid GPU temperature, rounded up", 100},
    {&Reading::cpuMHz, L"CPU clock", L"MHz", L"Peak core clock or Windows reported frequency", 0},
    {&Reading::gpuMHz, L"GPU clock", L"MHz", L"Peak reported GPU core clock", 0},
    {&Reading::vramMiB, L"GPU memory", L"MiB", L"Highest reported GPU memory usage", 0},
    {&Reading::cpuW, L"CPU package", L"W", L"Peak CPU package power", 0},
    {&Reading::gpuW, L"GPU power", L"W", L"Peak GPU package or GPU power", 0},
    {&Reading::fanRPM, L"Fastest fan", L"RPM", L"Fastest fan reported by the provider", 0},
    {&Reading::diskRead, L"Disk read", L"MiB/s", L"Selected logical volume, all processes", 0},
    {&Reading::diskWrite, L"Disk write", L"MiB/s", L"Selected logical volume, all processes", 0},
    {&Reading::read, L"Pulse read", L"MB/s", L"Process I/O including non-disk operations", 0},
    {&Reading::write, L"Pulse write", L"MB/s", L"Process I/O including non-disk operations", 0}};
constexpr int metricCount = sizeof(metrics) / sizeof(*metrics);
static int metricIndex;
static bool coreView;

static void healthAction(int id) {
  if (id >= 190 && id < 190 + metricCount) {
    metricIndex = id - 190;
    coreView = false;
  } else if (id == Metric) {
    metricIndex = (metricIndex + 1) % metricCount;
    coreView = false;
  } else if (id == CoreView)
    coreView = !coreView;
  else if (id == Interval || id == Range) {
    if (id == Interval) {
      int &t = prefs.intervalMs;
      t = t == 500 ? 1000 : t == 1000 ? 2000 : t == 2000 ? 5000 : 500;
    } else {
      int &t = prefs.rangeSeconds;
      t = t == 30 ? 60 : t == 60 ? 120 : t == 120 ? 300 : 30;
    }
    savePrefs();
  } else if (!busy && id >= Mode && id <= Limit) {
    armed = false;
    stressNotice[0] = 0;
    if (id == Mode)
      mode = (mode + 1) % 7;
    if (id == Duration)
      durationIndex = (durationIndex + 1) % 4;
    if (id == Intensity)
      stressIntensity = stressIntensity % 100 + 25;
    if (id == Limit)
      threshold = threshold >= 95 ? 60 : threshold + 5;
  }
}
static const wchar_t *readingNumber(double v) {
  return v < 0 ? L"—" : str(v >= 1000 ? L"%.0f" : v < 1 && v > 0 ? L"%.2f" : L"%.1f", v);
}
struct PlotRect {
  int x, y, width, height;
  double top;
  int offset(double value) const {
    return y + height - int(round(height * fmin(1., fmax(0., value / top))));
  }
  void grid() const {
    for (int j = 0; j <= 4; ++j) {
      int at = y + j * height / 4;
      line(x, at, x + width, at, c.line);
      txt(x - 52, at - 10, 44, 20, readingNumber(top * (4 - j) / 4), 12, c.muted, false, DT_RIGHT);
    }
  }
};
static void liveChart(int x, int y, int w, int h) {
  const auto &metric = metrics[metricIndex];
  double lo, mean, hi;
  bool any = monitorStats(metric.field, prefs.rangeSeconds, lo, mean, hi);
  double ceiling = fmax(metric.scale, 1.);
  if (metric.scale == 0 || hi > metric.scale) {
    double step = pow(10., floor(log10(fmax(.01, hi))));
    ceiling = step * ceil(1.05 * fmax(.01, hi) / step);
  }
  PlotRect chart{x + 64, y, w - 87, h, ceiling};
  chart.grid();
  txt(chart.x, y + h + 10, 94, 20, str(L"−%d s", prefs.rangeSeconds), 13, c.muted);
  txt(chart.x + chart.width - 56, y + h + 10, 56, 20, L"Now", 13, c.muted, false, DT_RIGHT);
  if (!any) {
    txt(chart.x, y + h / 2 - 17, chart.width, 34, L"No readings in this window", 14, c.muted, true,
        DT_CENTER);
    return;
  }
  int lastX = -1, lastY = 0;
  double end = readings[samples - 1].stamp;
  for (int i = monitorFirst(prefs.rangeSeconds); i < samples; ++i) {
    auto &r = readings[i];
    int at = chart.x + chart.width - int(round(chart.width * (end - r.stamp) / prefs.rangeSeconds));
    double value = r.*metric.field;
    if (r.phase)
      box(at - 1, y + h + 3, 3, 3, r.phase == 3 ? c.warn : c.good, 1);
    if (value < 0) {
      lastX = -1;
      continue;
    }
    int pos = chart.offset(value);
    if (lastX >= 0 && r.stamp - readings[i - 1].stamp <= 1.75 * prefs.intervalMs / 1000. + .1) {
      COLORREF fill = mix(c.panel, c.accent, .12);
      for (int j = lastX; j < at; ++j) {
        int start = lastY + (pos - lastY) * (j - lastX) / (at - lastX);
        line(j, start, j, y + h, fill);
      }
      line(lastX, lastY, at, pos, c.accent);
      line(lastX, lastY - 1, at, pos - 1, c.accent);
    } else
      dot(at, pos, 2, c.accent);
    lastX = at;
    lastY = pos;
  }
  if (lastX >= 0)
    dot(lastX, lastY, 4, c.accent);
}
static void coresChart(int x, int y, int w, int h) {
  if (!logicalCount) {
    txt(x, y, w, h, L"Logical processor counters unavailable", 15, c.muted, true, DT_CENTER);
    return;
  }
  int cols = int(ceil(sqrt(double(logicalCount) * w / h)));
  int rows = (logicalCount + cols - 1) / cols;
  int cw = w / cols, ch = h / rows;
  for (int j = 0; j < logicalCount; ++j) {
    int a = x + (j % cols) * cw, b = y + (j / cols) * ch;
    double v = logicalLoad[j];
    COLORREF tone = v < 0 ? c.raised : mix(c.soft, c.accent, v / 100.);
    box(a, b, cw - 3, ch - 3, tone, int(fmin(7, fmin(cw, ch) / 4)), high ? c.line : tone);
    COLORREF ink = v > 53 ? c.button : c.ink;
    if (cw >= 57 && ch >= 51) {
      txt(a, b + ch / 2 - 22, cw - 3, 18, str(L"LP %d", j), 12, ink, true, DT_CENTER);
      txt(a, b + ch / 2 - 4, cw - 3, 23, v < 0 ? L"—" : str(L"%.0f%%", v), 15, ink, true,
          DT_CENTER);
    } else if (cw >= 25 && ch >= 18)
      txt(a, b, cw - 3, ch - 3, v < 0 ? L"—" : str(L"%.0f", v), 11, ink, true, DT_CENTER);
  }
}
static void monitorPage() {
  int y = 167, h = H - y - 25;
  int x = L, w = (M - 14) * 48 / 100, table = x + w + 14, tw = R - table;
  const auto &metric = metrics[metricIndex];
  button(Interval, L, 110, 148, str(L"Sample   %.1f s", prefs.intervalMs / 1000.), 0,
         L"Change polling interval. LHM and disk probes run about once per second.");
  button(Range, L + 158, 110, 132, str(L"Range   %d s", prefs.rangeSeconds), 0,
         L"Choose the visible window for the chart and statistics");
  button(CoreView, L + 300, 110, 152, coreView ? L"Show timeline" : L"Logical CPUs",
         coreView ? 2 : 0, L"Display the latest per-processor utilization in logical order");
  button(!samples || busy ? -1 : SaveMonitor, R - 138, 110, 138, L"Export CSV", 0,
         L"Save all buffered readings with workload phase labels");
  txt(L + 467, 110, M - 618, 36, str(L"%.2f ms per sample", monitorCostMs), 13, c.muted, false,
      DT_RIGHT);

  panel(x, y, w, h);
  if (coreView) {
    txt(x + 20, y + 15, w - 40, 28, L"Logical processors", 19, c.ink, true);
    txt(x + 20, y + 45, w - 40, 24, L"Utilization %   ·   In order from top left", 14, c.muted);
    coresChart(x + 20, y + 84, w - 40, h - 167);
    for (int j = 0; j < 10; ++j)
      box(x + 22 + j * (w - 44) / 10, y + h - 65, (w - 44) / 10 - 2, 8,
          mix(c.soft, c.accent, j / 9.), 2);
    txt(x + 22, y + h - 54, 60, 28, L"0%", 13, c.muted);
    txt(x + w - 80, y + h - 54, 58, 28, L"100%", 13, c.muted, false, DT_RIGHT);
  } else {
    double value = samples ? readings[samples - 1].*metric.field : -1;
    button(Metric, x + 18, y + 16, 154, metric.label, 2, metric.description);
    txt(x + 183, y + 10, w - 202, 46,
        value < 0 ? L"Unavailable" : str(L"%ls %ls", readingNumber(value), metric.unit),
        value < 0 ? 15 : 24, value < 0 ? c.muted : c.accent, true, DT_RIGHT);
    txt(x + 20, y + 56, w - 38, 26, metric.description, 14, c.muted);
    liveChart(x, y + 107, w, h - 281);
    dot(x + 24, y + h - 120, 4, c.good);
    txt(x + 36, y + h - 134, 132, 28, L"Benchmark", 13, c.muted);
    dot(x + 168, y + h - 120, 4, c.warn);
    txt(x + 180, y + h - 134, w - 205, 28, L"Stress test", 13, c.muted);
    line(x + 20, y + h - 98, x + w - 20, y + h - 98, c.line);
    txt(x + 20, y + h - 87, w - 40, 24, L"Libre Hardware Monitor", 15, c.ink, true);
    txt(x + 20, y + h - 61, w - 40, 22, L"Optional sensors use the highest device values.", 13,
        c.muted);
    txt(x + 20, y + h - 40, w - 40, 22, L"A dash means no valid reading was available.", 13,
        c.muted);
  }
  panel(table, y, tw, h);
  const int cw = (tw - 189) / 4;
  int numbers = table + tw - 16 - 4 * cw;
  const wchar_t *heads[] = {L"Now", L"Min", L"Avg", L"Max"};
  label(table + 18, y + 13, 130, L"SENSOR");
  for (int j = 0; j < 4; ++j)
    txt(numbers + j * cw, y + 13, cw, 22, heads[j], 13, c.muted, true, DT_RIGHT);
  line(table + 16, y + 43, R - 16, y + 43, c.line);
  for (int i = 0; i < metricCount; ++i) {
    const auto &m = metrics[i];
    int a = y + 48 + i * (h - 58) / metricCount, b = y + 48 + (i + 1) * (h - 58) / metricCount;
    bool active = !coreView && i == metricIndex;
    int id = 190 + i;
    if (active || hover == id)
      box(table + 8, a, tw - 16, b - a, active ? c.soft : c.raised, 6);
    double values[4] = {samples ? readings[samples - 1].*m.field : -1};
    monitorStats(m.field, prefs.rangeSeconds, values[1], values[2], values[3]);
    txt(table + 18, a, numbers - table - 22, b - a, str(L"%ls  %ls", m.label, m.unit), 14,
        active ? c.accent : c.ink, active);
    for (int j = 0; j < 4; ++j)
      txt(numbers + j * cw, a, cw, b - a, readingNumber(values[j]), 14,
          j || values[j] < 0 ? c.muted
          : active           ? c.accent
                             : c.ink,
          !j, DT_RIGHT);
    target(id, table + 8, a, tw - 16, b - a, m.description);
  }
}
static const wchar_t *temperatureValue(int t) { return t > 0 ? str(L"%d °C", t) : L"—"; }
static void heatChart(int x, int y, int w, int h) {
  int limit = load.n ? load.limit : threshold;
  double maxT = fmax(100., 10. * ceil(fmax(load.peakCPU, load.peakGPU) / 10.));
  PlotRect chart{x + 64, y, w - 90, h, maxT};
  chart.grid();
  int cutoff = chart.offset(limit);
  for (int i = 0; i < chart.width - 5; i += 10)
    line(chart.x + i, cutoff, chart.x + i + 5, cutoff, c.warn);
  txt(chart.x, y + h + 6, 70, 22, L"0 s", 13, c.muted);
  txt(chart.x + chart.width - 70, y + h + 6, 70, 22,
      str(L"%d s", load.n ? load.seconds : durations[durationIndex]), 13, c.muted, false, DT_RIGHT);
  if (!load.n || (!load.peakCPU && !load.peakGPU)) {
    txt(chart.x, y + h / 2 - 16, chart.width, 32,
        load.n ? L"No temperature readings" : L"Chart starts with the test", 14, c.muted, true,
        DT_CENTER);
    return;
  }
  for (int k = 0; k < 2; ++k) {
    COLORREF color = k ? c.good : c.accent;
    int previous = -1, prevY = 0;
    for (int i = 0; i < load.n; ++i) {
      const auto &row = load.rows[i];
      int value = k ? row.gpu : row.cpu;
      if (!value) {
        previous = -1;
        continue;
      }
      int pos = chart.offset(value);
      int at = chart.x + int(round(chart.width * fmin(1., row.elapsed / load.seconds)));
      if (previous >= 0 && row.elapsed - load.rows[i - 1].elapsed <= 2.) {
        line(previous, prevY, at, pos, color);
        line(previous, prevY - 1, at, pos - 1, color);
      } else
        dot(at, pos, 2, color);
      previous = at;
      prevY = pos;
    }
    if (previous >= 0)
      dot(previous, prevY, 3, color);
  }
}
static void stressPage() {
  int col = (M - 36) / 4;
  const wchar_t *title[] = {L"WORKLOAD", L"DURATION", L"TARGET DUTY", L"TEMPERATURE LIMIT"};
  const wchar_t *values[] = {
      modes[mode], durationIndex ? str(L"%d min", durations[durationIndex] / 60) : L"15 s",
      str(L"%d%%", stressIntensity), str(L"%d °C", threshold)};
  const wchar_t *tips[] = {
      L"Cycle CPU verification, memory pattern checks, GPU output checks or a combination",
      L"Select 15 seconds or 1, 5 or 15 minutes",
      L"Approximate work time per batch. This does not set a power or temperature target.",
      L"Stop when a relevant temperature reaches this threshold. No firmware settings change."};
  for (int j = 0; j < 4; ++j) {
    int at = L + j * (col + 12);
    label(at, 107, col, title[j]);
    button(busy ? -1 : Mode + j, at, 135, j == 3 ? R - at : col, values[j], 0, tips[j], 38);
  }
  int mask = needed(testing ? load.mode : mode), coverage = sensors() & mask;
  bool partial = mask != coverage;
  COLORREF alert = armed ? c.bad : partial ? c.warn : c.good;
  const wchar_t *missing = coverage == 0   ? L"No relevant temperature cutoff available"
                           : coverage == 1 ? L"No GPU temperature cutoff available"
                                           : L"No CPU temperature cutoff available";
  const wchar_t *warning = partial ? missing : L"Required temperature readings available";
  box(L, 190, M, 94, mix(c.panel, alert, .07), 10, mix(c.panel, alert, .44));
  icon(L + 18, 207, Stress, alert);
  txt(L + 54, 200, M - 70, 24,
      stressNotice[0] ? stressNotice
      : armed         ? str(L"Confirm high load   ·   %ls", warning)
                      : warning,
      16, stressNotice[0] ? c.bad : alert, true);
  txt(L + 54, 225, M - 70, 23,
      L"High load can cause overheating or a crash. Save work, check cooling and stay nearby.", 14,
      c.ink);
  txt(L + 54, 248, M - 70, 23,
      L"CPU/GPU readings do not cover DIMMs. A lost reading stops the test. Press Esc to stop "
      L"immediately.",
      14, c.ink);

  int y = 300, h = H - y - 25, w = (M - 14) * 57 / 100, t = L + w + 14, tw = R - t;
  panel(L, y, w, h);
  txt(L + 20, y + 13, w - 40, 28, L"Temperature trace", 18, c.ink, true);
  dot(L + 24, y + 61, 4, c.accent);
  txt(L + 36, y + 49, 132, 24, str(L"CPU  %ls", temperatureValue(cpuTemp)), 14, c.ink, true);
  dot(L + 176, y + 61, 4, c.good);
  txt(L + 188, y + 49, 132, 24, str(L"GPU  %ls", temperatureValue(gpuTemp)), 14, c.ink, true);
  txt(L + 325, y + 49, w - 345, 24, str(L"Limit  %d °C", load.n ? load.limit : threshold), 14,
      c.warn, true, DT_RIGHT);
  heatChart(L, y + 92, w, h - 195);
  line(L + 20, y + h - 63, L + w - 20, y + h - 63, c.line);
  txt(L + 20, y + h - 52, w - 40, 32,
      str(L"Peak CPU   %ls          Peak GPU   %ls", temperatureValue(load.peakCPU),
          temperatureValue(load.peakGPU)),
      14, c.muted, true);

  panel(t, y, tw, h);
  const auto &last = load.rows[load.n ? load.n - 1 : 0];
  int duration = load.n ? load.seconds : durations[durationIndex];
  double elapsed = last.elapsed;
  txt(t + 18, y + 13, tw - 36, 28,
      testing  ? L"Live verification"
      : load.n ? L"Last test"
               : L"Verification",
      18, c.ink, true);
  const wchar_t *description =
      load.n ? str(L"%ls   ·   %d%% duty   ·   %d s", modes[load.mode], load.intensity, duration)
             : L"No test has run in this session.";
  txt(t + 18, y + 44, tw - 36, 24, description, 14, c.muted);
  txt(t + 18, y + 76, tw - 36, 29, load.n ? str(L"%.1f s elapsed", elapsed) : L"Ready", 18, c.ink,
      true);
  if (testing)
    txt(t + 167, y + 76, tw - 185, 29, str(L"%.1f s left", fmax(0., duration - elapsed)), 14,
        c.muted, false, DT_RIGHT);
  progress(t + 18, y + 114, tw - 36, elapsed / duration, c.accent);
  const wchar_t *rows[] = {L"CPU checks", L"Memory passes", L"GPU checks", L"Detected mismatches"};
  int spacing = (h - 249) / 4;
  for (int j = 0; j < 4; ++j) {
    int a = y + 130 + j * spacing;
    bool active = load.n && (j == 3 || wants(load.mode, j));
    long count = j == 3 ? stressErrors() : last.count[j];
    txt(t + 18, a, tw - 150, spacing, rows[j], 14, c.muted);
    txt(R - 132, a, 114, spacing, active ? str(L"%ld", count) : L"—", 15,
        j == 3 && count ? c.bad : c.ink, true, DT_RIGHT);
  }
  line(t + 18, y + h - 112, R - 18, y + h - 112, c.line);
  txt(t + 18, y + h - 104, tw - 36, 32,
      load.n ? load.state : L"Start with a short test and watch temperatures.", 14,
      load.n && !testing && load.outcome >= 3 ? c.warn : c.ink, true);
  button(busy || !load.n ? -1 : SaveStress, t + 18, y + h - 58, tw - 36, L"Export stress report", 0,
         L"Save the last test, settings, readings and cumulative verification counts as CSV");
}
} // namespace ui
