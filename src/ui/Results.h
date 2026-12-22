#pragma once

namespace ui {
static int resultTest, resultPanel;
static void resultAction(int id) {
  if (busy)
    return;
  if (id == Details)
    resultPanel = (resultPanel + 1) % 3;
  if (id >= Stats && id < Stats + N) {
    resultTest = id - Stats;
    resultPanel = 0;
  }
}
static const wchar_t *unavailableReason(const Entry &e, int i) {
  if (e.method == 3)
    return L"Original samples were not recorded.";
  if (!selected(e.config, i))
    return L"This test was not selected.";
  if (!busy && sameRun(e, pending) && engineDetails.reason[i][0])
    return engineDetails.reason[i];
  return L"No complete set of valid samples.";
}
static void resultSummary(const Entry &e, const Entry *base) {
  int left = M * 35 / 100;
  panel(L, 110, M, 96);
  txt(L + 19, 119, left - 34, 28,
      e.name[0] ? e.name : str(L"%ls benchmark", PulseReport::profileTitle(e)), 19, c.ink, true);
  txt(L + 19, 147, left - 34, 22,
      str(L"%ls    ·    %d pass%ls    ·    %ls",
          e.name[0] ? PulseReport::profileTitle(e) : str(L"Method %d", e.method), e.passes,
          e.passes == 1 ? L"" : L"es", e.elapsed ? val(e.elapsed, L" s") : L"Legacy"),
      13, c.muted);
  txt(L + 19, 170, left - 34, 22, e.date, 14, c.muted);
  line(L + left, 127, L + left, 189, c.line);
  const wchar_t *labels[] = {L"Overall", L"CPU", L"GPU", L"Memory", L"Storage"};
  for (int i = 0; i < 5; i++) {
    int w = (M - left - 18) / 5, x = L + left + 9 + i * w;
    double pts = base ? stats::points(e, *base, i - 1) : 0;
    txt(x, 126, w, 22, labels[i], 13, c.muted, true, DT_CENTER);
    txt(x, 148, w, 39, pts ? str(pts < 1 || pts > 999999 ? L"%.3g" : L"%.0f", pts) : L"—", 23,
        i ? c.ink : c.accent, true, DT_CENTER);
  }
}
static void resultTable(const Entry &e, const Entry *base, int x, int y, int w, int h) {
  panel(x, y, w, h);
  int rowHeight = (h - 75) / N, top = y + 39;
  const int med = x + w - 286, cv = x + w - 153, delta = x + w - 85;
  label(x + 20, y + 9, med - x - 25, L"MEASUREMENT");
  txt(med, y + 9, 125, 22, L"MEDIAN", 13, c.muted, true, DT_RIGHT);
  txt(cv, y + 9, 58, 22, L"CV", 13, c.muted, true, DT_RIGHT);
  txt(delta, y + 9, 65, 22, L"VS REF.", 13, c.muted, true, DT_RIGHT);
  int flags = 0;
  for (int i = 0; i < N; ++i) {
    const int g = groupOf(i), ry = top + i * rowHeight, id = Stats + i;
    const bool activeRow = resultTest == i;
    if (i == beginAt[g] && i > 0)
      line(x + 16, ry, x + w - 16, ry, c.line);
    if (activeRow || hover == id)
      box(x + 9, ry + 1, w - 18, rowHeight - 2, activeRow ? c.soft : c.raised, 6);
    const auto d = stats::describe(e.sample[i], e.count[i]);
    flags += d.unstable();
    if (i == beginAt[g])
      icon(x + 18, ry + (rowHeight - 22) / 2, 10 + g, c.muted);
    txt(x + 50, ry, med - x - 54, rowHeight, jobs[i], 14, activeRow ? c.accent : c.ink, activeRow);
    auto measure = e.score[i] ? str(L"%.5g %ls", e.score[i], units[i]) : PulseReport::missing(e, i);
    txt(med, ry, 125, rowHeight, measure, 14, e.score[i] ? c.ink : c.muted, false, DT_RIGHT);
    txt(cv, ry, 58, rowHeight, d.count >= 2 ? val(d.cv, L"%") : L"—", 13,
        d.unstable() ? c.warn : c.muted, false, DT_RIGHT);
    double ratio = base ? stats::ratio(e, *base, i) : 0;
    double diff = 100 * (ratio - 1);
    txt(delta, ry, 65, rowHeight,
        !ratio ? L"—" : str(fabs(diff) > 999 ? L"%+.3g%%" : L"%+.1f%%", diff), 13,
        !ratio || fabs(diff) < .05 ? c.muted
        : diff > 0                 ? c.good
                                   : c.warn,
        false, DT_RIGHT);
    target(busy ? -1 : id, x + 10, ry + 1, w - 20, rowHeight - 2,
           e.score[i] ? str(L"%ls   ·   %.9g %ls    /    Select to inspect samples", jobs[i],
                            e.score[i], units[i])
                      : unavailableReason(e, i));
  }
  int bottom = top + N * rowHeight;
  line(x + 15, bottom + 2, x + w - 15, bottom + 2, c.line);
  const auto warning = base ? stats::mismatch(e, *base) : nullptr;
  const auto baseline = !base     ? L"Set a reference to calculate scores."
                        : warning ? warning
                                  : str(L"1,000 = %ls", base->name[0] ? base->name : base->date);
  txt(x + 18, bottom + 3, w - 36 - (flags ? 120 : 0), h - bottom + y - 6, baseline, 13,
      warning ? c.warn : c.muted);
  if (flags)
    txt(x + w - 137, bottom + 3, 119, h - bottom + y - 6, str(L"%d variable", flags), 13, c.warn,
        true, DT_RIGHT);
}
static bool regression(const Entry &e, int i) {
  if (!*e.date || !*e.processor || !e.score[i])
    return false;
  double prior[5];
  int n = 0;
  for (int j = 0; j < runs && n < 5; j++) {
    auto &r = history[j];
    if (!r.score[i] || !*r.date || wcscmp(r.date, e.date) >= 0 || stats::mismatch(e, r) ||
        wcscmp(e.processor, r.processor) || e.config.threads != r.config.threads ||
        (i == 3 && wcscmp(e.gpu, r.gpu)) || (i >= 8 && e.drive != r.drive))
      continue;
    prior[n++] = r.score[i];
  }
  if (n < 3)
    return false;
  double m = stats::describe(prior, n).median;
  return i == 7 ? e.score[i] >= m * 1.1 : e.score[i] <= m * .9;
}
static void resultSamples(const Entry &e, int x, int y, int w, int h) {
  int i = resultTest;
  auto d = stats::describe(e.sample[i], e.count[i]);
  txt(x, y, w, 26, jobs[i], 18, c.ink, true);
  txt(x, y + 29, w, 36,
      e.score[i] ? str(L"%.6g %ls", e.score[i], units[i]) : PulseReport::missing(e, i), 24,
      c.accent, true);
  txt(x, y + 66, w, 22, i == 7 ? L"Lower is better" : L"Higher is better", 13, c.muted);
  if (d.count >= 5)
    txt(x + w / 2, y + 66, w - w / 2, 22,
        str(L"%d outlier%ls", d.outliers, d.outliers == 1 ? L"" : L"s"), 13,
        d.outliers ? c.warn : c.muted, false, DT_RIGHT);
  if (!d.count) {
    box(x, y + 107, w, 101, c.raised, 8);
    RECT note = {px(x + 15), px(y + 124), px(x + w - 15), px(y + 194)};
    SetTextColor(dc, c.warn);
    SelectObject(dc, font(14, false));
    DrawTextW(dc, unavailableReason(e, i), -1, &note, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
    return;
  }
  const int plotH = h - 246, bottom = y + 122 + plotH, step = w / d.count,
            bar = (int)fmin(68, step - 7);
  for (int k = 0; k < d.count; ++k) {
    int mid = x + (w - step * d.count) / 2 + k * step + step / 2;
    int height = (int)fmax(1, (int)round(plotH * e.sample[i][k] / d.sorted[d.count - 1]));
    box(mid - bar / 2, bottom - height, bar, height, c.accent, 3);
    txt(mid - step / 2, bottom + 3, step, 21, str(L"%d", k + 1), 13, c.muted, false, DT_CENTER);
    if (step >= 68)
      txt(mid - step / 2, bottom - height - 23, step, 22, str(L"%.4g", e.sample[i][k]), 12, c.ink,
          true, DT_CENTER);
  }
  line(x, bottom, x + w, bottom, c.line);
  txt(x, bottom + 25, w, 21,
      str(L"Pass order   ·   %.5g to %.5g %ls", d.sorted[0], d.sorted[d.count - 1], units[i]), 13,
      c.muted);
  auto row = [&](int j, const wchar_t *title, const wchar_t *value, COLORREF col) {
    txt(x, bottom + 53 + j * 23, w / 2, 23, title, 14, c.muted);
    txt(x + w / 2, bottom + 53 + j * 23, w - w / 2, 23, value, 14, col, true, DT_RIGHT);
  };
  row(0, L"Mean", str(L"%.6g %ls", d.mean, units[i]), c.ink);
  row(1, L"Std. deviation", d.count > 1 ? str(L"%.5g", d.sd) : L"—", c.ink);
  row(2, L"Variation",
      d.count >= 3 ? str(L"%.2f%%%ls", d.cv, d.unstable() ? L"   ·   Review" : L"")
                   : L"Need 3 passes",
      d.unstable() ? c.warn : c.ink);
}
static void resultSystem(const Entry &e, int x, int y, int w, int h) {
  const auto &p = e.config;
  auto pair = [&](int k, const wchar_t *title, const wchar_t *value) {
    const int row = y + k * h / 6;
    label(x, row, w, title);
    txt(x, row + 21, w, 23, value, 14, c.ink);
  };
  pair(0, L"PROCESSOR", e.processor);
  pair(1, L"GRAPHICS", e.gpu);
  pair(2, L"SYSTEM", e.os);
  pair(3, L"MEMORY", e.ram);
  pair(4, str(L"METHOD %d    /    %ls", e.method, PulseReport::profileTitle(e)),
       p.threads
           ? str(L"%d CPU worker%ls   ·   %.3g s   ·   %d pass%ls", p.threads,
                 p.threads == 1 ? L"" : L"s", p.seconds, p.passes, p.passes == 1 ? L"" : L"es")
           : L"Original worker count unknown");
  pair(5, L"WORKING SETS",
       str(L"%d MiB, %d worker%ls   /   %lc   %d MiB   QD %d", p.memoryMiB, p.memoryThreads,
           p.memoryThreads == 1 ? L"" : L"s", e.drive ? e.drive : L'?', p.blocks * 4,
           p.queueDepth));
}
static void resultExtras(const Entry &e, int x, int y, int w, int h) {
  int n = 0;
  auto field = [&](const wchar_t *name, double v, const wchar_t *unit) {
    int ry = y + n * h / 12;
    txt(x, ry, w * 56 / 100, h / 12, name, 14, c.muted);
    txt(x + w * 56 / 100, ry, w - w * 56 / 100, h / 12, v > 0 ? str(L"%.5g %ls", v, unit) : L"—",
        14, c.ink, true, DT_RIGHT);
    ++n;
  };
  field(L"CPU scaling", e.score[0] ? e.score[1] / e.score[0] : 0, L"×");
  field(L"Matrix", e.matrixGflops, L"GFLOPS");
  field(L"GPU copy", e.gpuCopyGBs, L"GB/s");
  field(L"GPU dispatch", e.gpuMilliseconds, L"ms");
  field(L"16 KiB access", e.cacheNs[0], L"ns");
  field(L"256 KiB access", e.cacheNs[1], L"ns");
  field(L"4 MiB access", e.cacheNs[2], L"ns");
  for (int i = 0; i < 4; i++)
    field(jobs[i + 8], e.storageUs[i], L"µs");
  txt(x, y + h - h / 12, w, h / 12, L"Supplementary values are unscored.", 13, c.muted);
}
static void resultsPage() {
  if (!hasCurrent) {
    panel(L, 110, M, H - 135);
    int x = L + M / 2, y = 110 + (H - 135) / 2;
    icon(x - 11, y - 98, Results, c.accent);
    txt(L, y - 64, M, 38, L"No suite result selected", 24, c.ink, true, DT_CENTER);
    txt(L, y - 18, M, 28, L"Run a benchmark, open History or import a Pulse CSV or JSON file.", 15,
        c.muted, false, DT_CENTER);
    button(busy ? -1 : Import, x - 80, y + 36, 160, L"Import results", 2);
    return;
  }
  static Entry displayed;
  if (!sameRun(displayed, current)) {
    displayed = current;
    resultPanel = 0;
    resultTest = 0;
    while (resultTest < N - 1 && !current.score[resultTest])
      ++resultTest;
  }
  auto &e = current;
  auto base = refIndex >= 0 && refIndex < refCount ? refs + refIndex : nullptr;
  resultSummary(e, base);
  int tw = M * 60 / 100, y = 219, h = H - 74 - y;
  resultTable(e, base, L, y, tw, h);
  int x = L + tw + 13, w = R - x;
  panel(x, y, w, h);
  const wchar_t *heading[] = {L"Samples", L"Configuration", L"Diagnostics"};
  const wchar_t *next[] = {L"Setup   ›", L"Metrics   ›", L"Samples   ›"};
  txt(x + 18, y + 11, w - 145, 31, heading[resultPanel], 17, c.ink, true);
  button(busy ? -1 : Details, R - 120, y + 11, 102, next[resultPanel], 0,
         L"Cycle samples, system setup and extra metrics", 30);
  line(x + 18, y + 53, R - 18, y + 53, c.line);
  x += 18;
  w -= 36;
  y += 65;
  h -= 101;
  if (resultPanel == 0)
    resultSamples(e, x, y, w, h);
  else if (resultPanel == 1)
    resultSystem(e, x, y, w, h);
  else
    resultExtras(e, x, y, w, h);
  bool slower = resultPanel == 0 && regression(e, resultTest);
  auto hint = slower             ? L"≥10% worse vs. prior median. Retest."
              : e.background     ? L"High CPU use before this run"
              : e.method == 3    ? L"Legacy summary   ·   Medians only"
              : resultPanel == 0 ? L"Select a row to inspect its samples."
              : resultPanel == 1 ? L"RAM size is shared across workers."
                                 : L"Storage times show mean completion.";
  txt(x, y + h + 4, w, 23, hint, 13, slower || e.background ? c.warn : c.muted);
  int t = H - 61;
  button(busy ? -1 : Import, L, t, 85, L"Import");
  button(busy || e.method != 4 ? -1 : RunAgain, L + 93, t, 110, L"Run again");
  button(busy ? -1 : Reference, L + 211, t, 148, L"Set reference", 0,
         L"Name this run as a 1,000-point reference");
  button(busy ? -1 : Anon, R - 428, t, 204,
         anonymous ? L"Hide identity   ·   On" : L"Hide identity   ·   Off", anonymous ? 2 : 0,
         L"Remove hardware names, date, run name and notes from copies and exports");
  button(busy ? -1 : Clip, R - 216, t, 88, L"Copy");
  button(busy ? -1 : Export, R - 120, t, 120, L"Export", 1,
         L"Save a CSV, JSON, HTML or PNG report");
}
} // namespace ui
