#pragma once
static Settings prefs;
static Entry history[200], refs[16], current;
static int runs, refCount, refIndex = -1, viewIndex = -1, third = -1;
static bool hasCurrent;
static const wchar_t *profiles[] = {L"Quick", L"Standard", L"Extended", L"Custom", L"Legacy"};
static bool sameRun(const Entry &a, const Entry &b) {
  return !stats::mismatch(a, b) && a.config.threads == b.config.threads && !wcscmp(a.gpu, b.gpu) &&
         !wcscmp(a.date, b.date) && !wcscmp(a.processor, b.processor) &&
         !memcmp(a.score, b.score, sizeof(a.score));
}
static void alert(const wchar_t *msg) {
  MessageBoxW(win, msg, L"Pulse Benchmark", MB_ICONINFORMATION);
}
static void savePrefs() {
  if (!library::saveSettings(prefs))
    alert(library::status());
}
static void saveRuns() {
  if (prefs.localHistory && !library::saveHistory(history, runs))
    alert(library::status());
}
static void trim(int limit) {
  while (runs > limit) {
    int i = runs - 1;
    while (i >= 0 && history[i].favorite)
      i--;
    if (i < 0)
      break;
    memmove(&history[i], &history[i + 1], (runs - i - 1) * sizeof(Entry));
    runs--;
    if (viewIndex == i)
      viewIndex = -1;
    else if (viewIndex > i)
      viewIndex--;
    if (third == i)
      third = -1;
    else if (third > i)
      third--;
  }
}
static void selectRun(int i) {
  if (i >= 0 && i < runs) {
    current = history[i];
    viewIndex = i;
    hasCurrent = true;
  }
}
static void remember(const Entry &e) {
  for (int i = 0; i < runs; i++)
    if (sameRun(e, history[i])) {
      selectRun(i);
      return;
    }
  trim(prefs.retention - 1);
  current = e;
  hasCurrent = true;
  viewIndex = -1;
  if (runs == 200) {
    alert(L"All 200 slots are favorites. The new result is available for export only.");
    return;
  }
  memmove(history + 1, history, sizeof(Entry) * runs++);
  if (third >= 0)
    third++;
  history[0] = e;
  viewIndex = 0;
  saveRuns();
}
static void setProfile(int k) {
  plan = k == 3 ? prefs.custom : preset(k, sys.workers);
  if (plan.threads > sys.workers)
    plan.threads = sys.workers;
  prefs.profile = k;
}
static void customize() {
  prefs.profile = plan.profile = 3;
  prefs.custom = plan;
  savePrefs();
}
static int jobCount() {
  int n = 0;
  for (int i = 0; i < N; i++)
    n += selected(plan, i);
  return n;
}
static double writeMiB() {
  bool any = false;
  for (int i = 8; i < N; ++i)
    any |= selected(plan, i);
  return any ? (4. + (selected(plan, 11) ? 1. / 64 : 0)) * plan.blocks * plan.passes : 0;
}
static Entry pending;
static int missing;
static double stepStart;
static void beginSuite() {
  pending = {};
  pending.config = plan;
  pending.method = 4;
  pending.passes = plan.passes;
  copyText(pending.processor, sys.processor);
  copyText(pending.gpu, sys.gpu);
  copyText(pending.ram, sys.capacity);
  copyText(pending.os, sys.os);
  pending.drive = sys.location[0];
  SYSTEMTIME t;
  GetLocalTime(&t);
  fmt(pending.date, 60, L"%04d-%02d-%02d   %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour,
      t.wMinute, t.wSecond);
  pending.background = samples && readings[samples - 1].cpu >= 20;
  InterlockedExchange(&cancel, 0);
  completed = passIndex = missing = 0;
  active = -1;
  total = jobCount() * plan.passes;
  busy = true;
  startTime = now();
  copyText(message, L"Starting benchmark");
}
static void suiteEvent(UINT event, WPARAM i, LPARAM payload) {
  if (event == STEP) {
    active = (int)i;
    passIndex = (int)payload;
    stepStart = now();
    fmt(message, 128, L"%ls   /   %ls", groups[groupOf(active)], jobs[active]);
  } else if (event == RESULT) {
    double v = *(double *)payload;
    if (v > 0 && isfinite(v) && pending.count[i] < plan.passes)
      pending.sample[i][pending.count[i]++] = v;
    completed++;
    active = -1;
  } else if (event == DONE) {
    busy = false;
    active = -1;
    pending.elapsed = now() - startTime;
    if (stopped()) {
      copyText(message, L"Cancelled   /   no result saved");
      return;
    }
    for (int j = 0; j < N; j++)
      if (selected(plan, j)) {
        if (pending.count[j] == plan.passes)
          pending.score[j] = stats::describe(pending.sample[j], pending.count[j]).median;
        else {
          missing++;
          pending.count[j] = 0;
          memset(pending.sample[j], 0, sizeof(pending.sample[j]));
        }
      }
    memcpy(pending.storageUs, engineDetails.storageUs, sizeof(pending.storageUs));
    memcpy(pending.cacheNs, engineDetails.cacheNs, sizeof(pending.cacheNs));
    pending.gpuMilliseconds = engineDetails.gpuMilliseconds;
    pending.matrixGflops = engineDetails.matrixGflops;
    pending.gpuCopyGBs = engineDetails.gpuCopyGBs;
    if (missing)
      fmt(message, 128, L"Finished   /   %d unavailable", missing);
    else
      fmt(message, 128, L"Complete in %.1f seconds", pending.elapsed);
  }
}
static void launch() {
  if (!jobCount()) {
    alert(L"Select at least one benchmark.");
    return;
  }
  if (writeMiB()) {
    checkVolume();
    if (sys.freeBytes < (unsigned long long)(plan.blocks * 4 + 32) * MiB) {
      alert(L"Insufficient free space or inaccessible folder. Select a different drive or reduce "
            L"file size.");
      return;
    }
  }
  beginSuite();
  auto h = (HANDLE)_beginthreadex(NULL, 0, benchmark, NULL, 0, NULL);
  if (h)
    CloseHandle(h);
  else {
    busy = false;
    alert(L"Unable to create a benchmark worker.");
  }
}
