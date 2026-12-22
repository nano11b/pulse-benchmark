#pragma once
namespace ui {
static bool inventory;
static void systemPage() {
  button(Detail, L, 108, 154, L"Back to overview");
  button(busy || gpuCount < 1 ? -1 : Gpu, L + 166, 108, 220,
         str(L"Graphics adapters  ·  %d", gpuCount));
  button(busy ? -1 : Folder, R - 286, 108, 138, L"Select folder");
  button(busy ? -1 : Health, R - 137, 108, 137, L"Drive health");
  const wchar_t *keys[] = {L"Processor",   L"Architecture", L"Cores",        L"Topology",
                           L"Clock",       L"Cache",        L"Instructions", L"Graphics",
                           L"GPU memory",  L"Driver",       L"DirectX",      L"Memory",
                           L"Modules",     L"Storage",      L"Volume",       L"Windows",
                           L"Motherboard", L"BIOS",         L"Power plan",   L"Power source"};
  const wchar_t *values[] = {sys.processor,   sys.architecture, sys.cores,        sys.hybrid,
                             sys.clock,       sys.cache,        sys.instructions, sys.gpu,
                             sys.gpuMemory,   sys.gpuDriver,    sys.directX,      sys.capacity,
                             sys.ramConfig,   sys.drive,        sys.volume,       sys.os,
                             sys.motherboard, sys.bios,         sys.power,        sys.battery};
  panel(L, 159, M, H - 181);
  for (int i = 0; i < 20; i++) {
    int y = 166 + (H - 195) * i / 20, h = (H - 195) / 20;
    txt(L + 22, y, 150, h, keys[i], 14, c.muted);
    txt(L + 180, y, M - 200, h, values[i], 14, c.ink, true);
  }
}
// An abstract landscape, kept visually separate from the measured activity plots.
static void terrain() {
  if (high)
    return;
  int x = L + M * 36 / 100, w = R - x - 1, y = 111, h = 181;
  int saved = SaveDC(dc);
  HRGN region = CreateRoundRectRgn(px(L + 1), px(y), px(R), px(y + h + 1), px(22), px(22));
  SelectClipRgn(dc, region);
  DeleteObject(region);
  COLORREF ocean = light ? RGB(206, 235, 251) : RGB(13, 43, 63);
  for (int i = 0; i < w; i++)
    box(x + i, y, 1, h, mix(c.panel, ocean, (double)i / w));
  int prev[111] = {};
  for (int j = 0; j <= 26; j++) {
    double z = j / 26.;
    int last = 0;
    for (int i = 0; i <= 110; i++) {
      double u = i / 110., a = u - .61 + .18 * z, b = u - .86 - .12 * z;
      int v = y + (int)(98 + 88 * z - (87 - 32 * z) * exp(-a * a * 32) -
                        (54 + 14 * z) * exp(-b * b * 80) + 12 * sin(17 * u + 4 * z) +
                        7 * sin(28 * u - 3 * z));
      int at = x + w * i / 110;
      double f = fmin(1., u * 3) * (.32 + .68 * pow(1 - z, 2));
      COLORREF col = mix(mix(c.panel, ocean, u),
                         mix(c.accent, light ? RGB(33, 120, 215) : RGB(38, 115, 249), z), f);
      if (j && i % 2 == 0)
        line(at, prev[i], at, v, mix(col, ocean, .5));
      if (i)
        line(x + w * (i - 1) / 110, last, at, v, col);
      if (!(i % 8) && !(j % 6) && u > .3)
        dot(at, v, 2, col);
      prev[i] = last = v;
    }
  }
  RestoreDC(dc, saved);
}
static void activity(int x, int y, int w, double Reading::*metric, const wchar_t *title,
                     COLORREF col) {
  auto value = samples ? readings[samples - 1].*metric : -1.;
  txt(x, y, w - 70, 24, title, 15, c.ink, true);
  txt(x + w - 80, y, 80, 24, val(value, L"%"), 16, col, true, DT_RIGHT);
  for (int i = 0; i < 3; i++)
    line(x, y + 38 + 24 * i, x + w, y + 38 + 24 * i, c.line);
  int xp = 0, yp = 0;
  for (int j = monitorFirst(60); j < samples; j++) {
    const auto &r = readings[j];
    double v = r.*metric;
    if (v < 0) {
      xp = 0;
      continue;
    }
    int xx = x + w - (int)((readings[samples - 1].stamp - r.stamp) * w / 60),
        yy = y + 86 - (int)(.48 * v);
    if (xx < x)
      continue;
    if (xp) {
      line(xp, yp, xx, yy, col);
      line(xp, yp + 1, xx, yy + 1, col);
    }
    xp = xx;
    yp = yy;
  }
  if (xp)
    dot(xp, yp, 3, col);
}
static void homePage() {
  if (inventory) {
    systemPage();
    return;
  }
  panel(L, 110, M, 183);
  terrain();
  bool warning = samples && readings[samples - 1].cpu >= 20;
  COLORREF col = busy ? c.accent : warning || !jobCount() ? c.warn : c.good;
  dot(L + 31, 143, 4, col);
  txt(L + 45, 132, M / 2, 22,
      busy          ? L"IN PROGRESS"
      : !jobCount() ? L"SELECT TESTS"
      : warning     ? L"BACKGROUND LOAD"
                    : L"READY TO RUN",
      13, col, true);
  txt(L + 26, 160, M / 2, 42, str(L"%ls benchmark", profiles[plan.profile]), 28, c.ink, true);
  txt(L + 27, 203, M / 2, 23,
      str(L"%d tests    ·    %d sample%ls    ·    %.0f MiB writes", jobCount(), plan.passes,
          plan.passes == 1 ? L"" : L"s", writeMiB()),
      15, c.muted);
  button(Back, L + 27, 241, 158, busy ? L"View progress" : L"Configure tests", 0,
         L"Open benchmark settings", 34);
  int w = M * 61 / 100, x = L + w + 17, z = R - x;
  panel(L, 311, w, H - 337);
  panel(x, 311, z, H - 337);
  txt(L + 23, 329, w - 185, 32, L"System overview", 19, c.ink, true);
  button(Detail, L + w - 133, 329, 112, L"All details", 0, L"View full hardware inventory", 32);
  const wchar_t *names[] = {L"Processor", L"Graphics", L"Memory", L"Storage"};
  const wchar_t *data[] = {sys.processor, sys.gpu, sys.capacity, sys.volume};
  for (int i = 0; i < 4; i++) {
    int y = 374 + (H - 470) * i / 4, h = (H - 470) / 4;
    line(L + 22, y, L + w - 22, y, c.line);
    box(L + 22, y + h / 2 - 19, 38, 38, c.raised, 9);
    icon(L + 30, y + h / 2 - 11, i + 10, c.accent);
    txt(L + 76, y + h / 2 - 23, w - 96, 21, names[i], 13, c.muted);
    txt(L + 76, y + h / 2, w - 96, 23, data[i], 15, c.ink, true);
  }
  line(L + 22, H - 96, L + w - 22, H - 96, c.line);
  txt(L + 22, H - 82, w - 42, 42, sys.os, 14, c.muted);
  txt(x + 22, 329, z - 115, 32, L"Live activity", 19, c.ink, true);
  txt(R - 100, 329, 76, 32, L"60 sec", 14, c.muted, false, DT_RIGHT);
  activity(x + 22, 382, z - 44, &Reading::cpu, L"CPU", c.accent);
  activity(x + 22, 494, z - 44, &Reading::ram, L"Memory", c.good);
  line(x + 22, 601, R - 22, 601, c.line);
  label(x + 22, 614, z - 43, L"LATEST RUN");
  const Entry *last = runs ? history : nullptr;
  txt(x + 22, 640, z - 44, 26,
      last ? str(L"%ls    ·    %ls", profiles[last->config.profile], last->date)
           : L"No completed runs yet",
      15, c.ink, true);
  txt(x + 22, 670, z - 44, 30,
      last ? str(L"Method %d    ·    View result", last->method)
           : L"Run a benchmark to see results here.",
      14, c.muted);
  if (last)
    target(HistoryResults, x + 18, 609, z - 36, 94, L"View the latest result");
}
static void settingsPage() {
  const wchar_t *themes[] = {L"System", L"Dark", L"Light"};
  const wchar_t *names[] = {L"Appearance",          L"Reduced motion",    L"Completion sound",
                            L"Save local history",  L"History retention", L"Cloudflare auto-save",
                            L"Default test folder", L"Reset settings"};
  const wchar_t *notes[] = {
      L"Follow Windows or override the color scheme.",
      L"Disable navigation transitions.",
      L"Play a Windows sound when a test finishes.",
      L"Keep suite runs in your local Windows profile. Off keeps existing files.",
      L"Favorites are protected. Applies to the next saved run.",
      cloudNotice,
      *prefs.folder ? prefs.folder : L"Use the Windows temporary folder.",
      L"Restore defaults. Saved runs and cloud consent stay unchanged."};
  int ids[] = {Theme, Motion, Sound, Local, Retention, Cloud, SaveFolder, Reset};
  const wchar_t *values[] = {themes[prefs.theme],
                             prefs.reducedMotion ? L"On" : L"Off",
                             prefs.sound ? L"On" : L"Off",
                             prefs.localHistory ? L"On" : L"Off",
                             str(L"%d runs", prefs.retention),
                             cloudOn ? L"On" : L"Off",
                             L"Choose folder",
                             L"Restore"};
  panel(L, 110, M, H - 137);
  for (int i = 0; i < 8; i++) {
    int y = 118 + (H - 153) * i / 8, h = (H - 153) / 8;
    if (i)
      line(L + 22, y, R - 22, y, c.line);
    txt(L + 24, y + h / 2 - 24, M - 310, 23, names[i], 16, c.ink, true);
    txt(L + 24, y + h / 2 + 1, M - 310, 22, notes[i], 14, c.muted);
    button(busy || (i == 5 && syncing) ? -1 : ids[i], R - 174, y + h / 2 - 18, 150, values[i], 0,
           notes[i]);
    if (i == 5 && cloudOn)
      button(busy || syncing ? -1 : Sync, R - 275, y + h / 2 - 18, 90, L"Refresh");
  }
}
static void aboutPage() {
  panel(L, 110, M, H - 137);
  txt(L + 28, 132, 500, 46, L"Pulse Benchmark   4.0.0", 26, c.ink, true);
  const wchar_t *headings[] = {L"Benchmark method 4", L"Reference scoring",  L"Safety and sensors",
                               L"Your data",          L"Keyboard shortcuts", L"Troubleshooting"};
  const wchar_t *explanation[] = {L"Repeated, warmed workloads. Results use the median. A sample "
                                  L"CV over 5% signals variability.",
                                  L"Your reference scores 1,000. Equal geometric weights per "
                                  L"component. Lower latency is better.",
                                  L"Use Libre Hardware Monitor for compatible temperatures. "
                                  L"Missing readings cannot protect hardware.",
                                  L"Session only by default. Local history and encrypted "
                                  L"Cloudflare auto-save are separate settings.",
                                  L"Tab to move focus, Enter to select, F5 to run the suite, Esc "
                                  L"to stop, Ctrl + 1–9 to navigate.",
                                  L"Check power mode, free space and graphics drivers. See the "
                                  L"included guide for hardware limits."};
  for (int i = 0; i < 6; i++) {
    int y = 195 + i * (H - 226) / 6;
    line(L + 28, y, R - 28, y, c.line);
    txt(L + 28, y + 12, M - 54, 26, headings[i], 17, c.accent, true);
    txt(L + 28, y + 41, M - 54, 25, explanation[i], 15, c.ink);
  }
}
} // namespace ui
