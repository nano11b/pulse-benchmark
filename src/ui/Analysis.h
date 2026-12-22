#pragma once
namespace ui {
static wchar_t query[64];
static int visible[200], shown, offset, sortBy, filterBy, trendIndex;
static const wchar_t *entryName(const Entry &e) {
  return *e.name ? e.name : *e.date ? e.date : L"Imported result";
}
static bool contains(const wchar_t *text) {
  return !*query || FindStringOrdinal(FIND_FROMSTART, text, -1, query, -1, TRUE) >= 0;
}
static void filterRuns() {
  shown = 0;
  for (int i = 0; i < runs; i++) {
    auto &e = history[i];
    if (filterBy == 1 && !e.favorite)
      continue;
    if (filterBy >= 2 && filterBy - 2 != e.config.profile)
      continue;
    if (!(contains(e.name) || contains(e.notes) || contains(e.date) || contains(e.processor) ||
          contains(e.gpu)))
      continue;
    int j = shown++;
    while (j) {
      auto &v = history[visible[j - 1]];
      int order =
          sortBy == 2 ? _wcsicmp(e.name, v.name) : wcscmp(e.date, v.date) * (sortBy == 1 ? 1 : -1);
      if (order >= 0)
        break;
      visible[j] = visible[j - 1];
      j--;
    }
    visible[j] = i;
  }
  if (offset >= shown)
    offset = shown ? (shown - 1) / 6 * 6 : 0;
}
static void trendChart(int x, int y, int w, int h) {
  panel(x, y, w, h);
  button(Trend, x + 16, y + 13, 182, jobs[trendIndex], 0, L"Choose a measurement for this trend",
         32);
  int indices[200], n = 0;
  double lo = 1e30, hi = 0;
  if (hasCurrent)
    for (int i = 0; i < runs; i++) {
      auto &e = history[i];
      double v = e.score[trendIndex];
      if (!v || stats::mismatch(e, current) || !*e.date)
        continue;
      int j = n++;
      while (j && wcscmp(e.date, history[indices[j - 1]].date) < 0) {
        indices[j] = indices[j - 1];
        j--;
      }
      indices[j] = i;
      lo = fmin(lo, v);
      hi = fmax(hi, v);
    }
  txt(x + 208, y + 14, w - 224, 31, str(L"%d matching  ·  %ls", n, units[trendIndex]), 13, c.muted,
      false, DT_RIGHT);
  if (n < 2) {
    txt(x + 17, y + 59, w - 34, h - 66, L"Needs two compatible dated runs", 14, c.muted, false,
        DT_CENTER);
    return;
  }
  int last = 0, lastY = 0;
  for (int j = 0; j < n; j++) {
    double v = history[indices[j]].score[trendIndex];
    int xx = x + 25 + j * (w - 50) / (n - 1),
        yy = y + h - 39 - (int)((h - 103) * (hi == lo ? .5 : (v - lo) / (hi - lo)));
    if (j)
      line(last, lastY, xx, yy, c.accent);
    dot(xx, yy, n < 50 ? 3 : 1, c.accent);
    last = xx;
    lastY = yy;
  }
  txt(x + 20, y + h - 28, w - 40, 22, str(L"Oldest to newest    ·    %ls – %ls", val(lo), val(hi)),
      13, c.muted, false, DT_CENTER);
}
static void historyPage() {
  filterRuns();
  const wchar_t *sortLabels[] = {L"Newest first", L"Oldest first", L"Name"};
  button(Search, L, 110, 210, *query ? query : L"Search runs", 0,
         L"Search names, notes, dates or hardware");
  button(Sort, L + 220, 110, 136, sortLabels[sortBy]);
  button(Filter, L + 366, 110, 124,
         filterBy == 0   ? L"All runs"
         : filterBy == 1 ? L"Favorites"
                         : profiles[filterBy - 2]);
  button(busy ? -1 : Import, R - 135, 110, 135, L"Import file");
  panel(L, 162, M, 336);
  txt(L + 20, 169, 315, 30, str(L"%d matching   /   %d total", shown, runs), 14, c.muted, true);
  txt(R - 440, 169, 420, 30,
      prefs.localHistory ? L"Local history enabled"
                         : L"Local history off   ·   edits last this session",
      14, c.muted, false, DT_RIGHT);
  for (int j = 0; j < 6 && offset + j < shown; j++) {
    int i = visible[offset + j], y = 206 + j * 40;
    auto &e = history[i];
    if (i == viewIndex || hover == Rows + j)
      box(L + 9, y, M - 18, 38, i == viewIndex ? c.soft : c.raised, 6);
    txt(L + 19, y, 23, 38, e.favorite ? L"★" : L"·", 16, c.warn);
    txt(L + 49, y, 217, 38, entryName(e), 15, c.ink, true);
    txt(L + 280, y, 117, 38, profiles[e.config.profile], 14, c.muted);
    txt(L + 399, y, M - 585, 38, e.processor, 14, c.muted);
    txt(R - 183, y, 156, 38,
        e.method == 3 ? L"Legacy summary" : str(L"%d ×   ·   %.1f s", e.passes, e.elapsed), 14,
        c.muted, false, DT_RIGHT);
    target(Rows + j, L + 9, y, M - 18, 38, *e.notes ? e.notes : e.date);
  }
  if (!shown)
    txt(L + 25, 266, M - 50, 76,
        runs ? L"No matching runs. Clear search or change the filter."
             : L"Run the suite or import a Pulse JSON or CSV file.",
        17, c.muted, false, DT_CENTER);
  button(offset ? Previous : -1, R - 224, 454, 100, L"Previous", 0, nullptr, 32);
  button(offset + 6 < shown ? Next : -1, R - 116, 454, 99, L"Next", 0, nullptr, 32);
  txt(L + 21, 454, M - 270, 32,
      *library::status() ? library::status()
                         : str(L"Page %d of %d", offset / 6 + 1, shown ? (shown + 5) / 6 : 1),
      14, c.muted);
  int w = M * 52 / 100;
  panel(L, 513, w, H - 538);
  txt(L + 19, 525, w - 38, 29, hasCurrent ? entryName(current) : L"No run selected", 17, c.ink,
      true);
  txt(L + 19, 555, w - 38, 28, *current.notes ? current.notes : L"No notes", 14, c.muted);
  bool edit = hasCurrent && viewIndex >= 0 && !busy;
  button(edit ? RunName : -1, L + 18, 594, 103, L"Rename");
  button(edit ? Notes : -1, L + 129, 594, 103, L"Notes");
  button(edit ? Star : -1, L + 240, 594, 127, current.favorite ? L"Unfavorite" : L"Favorite");
  button(hasCurrent ? HistoryResults : -1, L + 18, 646, 142, L"View results", 2);
  button(hasCurrent && !busy ? Reference : -1, L + 169, 646, 176, L"Save reference");
  trendChart(L + w + 15, 513, M - w - 15, H - 538);
}
static void comparePage() {
  const Entry *b = refIndex >= 0 ? refs + refIndex : nullptr;
  const Entry *d = third >= 0 ? history + third : nullptr;
  int col = (M - 235) / 3;
  button(PickRef, L + 224, 110, col - 8, b ? entryName(*b) : L"Select reference");
  button(PickRun, L + 224 + col, 110, col - 8, hasCurrent ? entryName(current) : L"Select result");
  button(PickThird, L + 224 + col * 2, 110, col - 8, d ? entryName(*d) : L"Add another run");
  button(busy ? -1 : Import, L, 110, 196, L"Import result");
  panel(L, 159, M, H - 243);
  const wchar_t *reason = !hasCurrent ? L"Run the suite or import a result."
                          : !b        ? L"Save a named reference to calculate scores."
                                      : stats::mismatch(current, *b);
  if (!reason && d)
    reason = stats::mismatch(*d, *b);
  if (!reason && b && b->method == 3)
    reason = L"Legacy summaries   ·   worker counts unknown";
  txt(L + 18, 169, M - 40, 28,
      reason
          ? reason
          : L"Relative performance    ·    1,000 is the reference    ·    higher scores are better",
      15, reason ? c.warn : c.muted, true);
  const Entry *entries[] = {b, hasCurrent ? &current : nullptr, d};
  for (int i = 0; i < 3; i++) {
    auto e = entries[i];
    txt(L + 224 + i * col, 201, col - 8, 27,
        e ? str(L"%ls   ·   %ls", profiles[e->config.profile], e->processor) : L"—", 13, c.muted,
        false, DT_CENTER);
  }
  int y = 234, h = (H - 331) / 17;
  for (int j = -1; j < 4; j++) {
    for (int k = -1; k < (j == -1 ? 0 : beginAt[j + 1] - beginAt[j]); ++k, y += h) {
      int job = k == -1 ? -1 : beginAt[j] + k;
      if (k == -1)
        box(L + 10, y, M - 20, h, c.raised, 4);
      txt(L + 21, y, 193, h,
          k == -1 ? (j == -1 ? L"Overall score" : groups[j])
                  : str(L"%ls  ·  %ls", jobs[job], units[job]),
          k == -1 ? 15 : 13, k == -1 ? c.ink : c.muted, k == -1);
      for (int i = 0; i < 3; i++) {
        auto e = entries[i];
        double v = !e ? 0 : job < 0 ? (b ? stats::points(*e, *b, j) : 0) : e->score[job];
        double rel = (!i || !b || !e) ? 0 : job < 0 ? v / 1000 : stats::ratio(*e, *b, job);
        const wchar_t *delta = rel ? str(L"    %+.1f%%", (rel - 1) * 100) : L"";
        txt(L + 224 + col * i, y, col - 8, h,
            v ? str(job < 0 ? L"%.0f%ls" : L"%.2f%ls", v, delta) : L"—", 14,
            rel > 1.05         ? c.good
            : rel && rel < .95 ? c.bad
                               : c.ink,
            k == -1, DT_CENTER);
      }
    }
  }
  button(hasCurrent && !busy ? Reference : -1, L, H - 66, 175, L"Save reference");
  button(b && !busy ? ForgetRef : -1, L + 185, H - 66, 180, L"Remove reference");
  txt(L + 382, H - 66, M - 382, 36, L"Missing or incompatible data leaves scores blank.", 14,
      c.muted, false, DT_RIGHT);
}
} // namespace ui
