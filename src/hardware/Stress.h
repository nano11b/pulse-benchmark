#pragma once
static unsigned __stdcall burnGpu(void *) {
  double result = gpu(load.seconds, true);
  if (!stopped() && (!result || !InterlockedCompareExchange(batches + 2, 0, 0)))
    halt(7);
  return 0;
}
static unsigned __stdcall loadWorker(void *) {
  HANDLE handles[telemetry::maxThreads + 2];
  int n = 0;
  auto launch = [&](unsigned(__stdcall *fn)(void *), uintptr_t arg = 0) {
    HANDLE h = (HANDLE)_beginthreadex(nullptr, 0, fn, (void *)arg, 0, nullptr);
    if (!h)
      halt(6);
    else
      handles[n++] = h;
  };
  if (wants(load.mode, 2))
    launch(burnGpu);
  if (wants(load.mode, 1) && !stopped())
    launch(burnRam);
  for (int j = 0; j < load.threads && !stopped(); ++j)
    launch(burnCpu, j);
  for (int j = 0; j < n; ++j) {
    while (WaitForSingleObject(handles[j], 100) == WAIT_TIMEOUT) {
      telemetry::Guard guard;
      telemetry::expire();
    }
    CloseHandle(handles[j]);
  }
  {
    telemetry::Guard guard;
    telemetry::expire();
    telemetry::watching = 0;
  }
  PostMessage(win, STRESS_DONE, 0, 0);
  return 0;
}

static wchar_t stressNotice[124];
static void startLoad() {
  stressNotice[0] = 0;
  if (testing) {
    InterlockedExchange(&cancel, 1);
    return;
  }
  if (busy)
    return;
  static int armedMode, armedLimit, armedSeconds, armedIntensity, armedCoverage;
  static double armedAt;
  {
    telemetry::Guard guard;
    telemetry::updateView();
    int mask = needed(mode);
    int coverage = sensors() & mask;
    if (telemetry::protection(mask, threshold, telemetry::published, {})) {
      armed = false;
      copyText(stressNotice, L"Temperature already at limit. Let the system cool.");
      return;
    }
    if (wants(mode, 2) && !sys.adapter) {
      armed = false;
      copyText(stressNotice, L"No compatible graphics adapter detected.");
      return;
    }
    if (!armed || now() - armedAt > 60 || mode != armedMode || threshold != armedLimit ||
        durations[durationIndex] != armedSeconds || stressIntensity != armedIntensity ||
        coverage != armedCoverage) {
      armedMode = mode;
      armedLimit = threshold;
      armedSeconds = durations[durationIndex];
      armedIntensity = stressIntensity;
      armedCoverage = coverage;
      armedAt = now();
      armed = true;
      return;
    }
    // A double-click on Review must not count as a deliberate confirmation.
    if (now() - armedAt < GetDoubleClickTime() / 1000.)
      return;
    armed = false;
    busy = testing = true;
    load = {};
    load.mode = mode;
    load.seconds = armedSeconds;
    load.limit = threshold;
    load.intensity = stressIntensity;
    load.threads = wants(mode, 0) ? sys.workers : 0;
    load.coverage = coverage;
    InterlockedExchange(&failure, 0);
    InterlockedExchange(&mismatchCount, 0);
    for (auto &x : batches)
      InterlockedExchange(&x, 0);
    InterlockedExchange(&cancel, 0);
    telemetry::watching = mask;
    telemetry::watchLimit = threshold;
    load.began = now();
    loadSample();
  }
  copyText(message, L"Stress test running");
  copyText(load.state, L"Verifying results under load");
  HANDLE h = (HANDLE)_beginthreadex(nullptr, 0, loadWorker, nullptr, 0, nullptr);
  if (h)
    CloseHandle(h);
  else {
    telemetry::Guard guard;
    telemetry::watching = 0;
    halt(6);
    PostMessage(win, STRESS_DONE, 0, 0);
  }
}
static void finishLoad() {
  receiveSensors();
  loadSample();
  busy = testing = false;
  const wchar_t *causes[] = {L"",
                             L"Failed · CPU calculation mismatch",
                             L"Failed · Memory pattern mismatch",
                             L"Failed · GPU output mismatch",
                             L"Thermal stop · Temperature limit reached",
                             L"Safety stop · Temperature reading lost",
                             L"Failed · Resources or affinity unavailable",
                             L"Failed · Direct3D unavailable or interrupted"};
  int reason = InterlockedCompareExchange(&failure, 0, 0);
  bool incomplete = false;
  for (int j = 0; j < 3; ++j)
    if (wants(load.mode, j) && !load.rows[load.n - 1].count[j])
      incomplete = true;
  load.outcome = reason == 4 || reason == 5 ? reason
                 : reason                   ? 3
                 : stopped()                ? 2
                 : incomplete               ? 0
                                            : 1;
  copyText(load.state, reason       ? causes[reason]
                       : stopped()  ? L"Cancelled by user"
                       : incomplete ? L"Incomplete · Missing device checks"
                                    : L"Completed without a detected mismatch");
  copyText(message, load.state);
}
static bool exportStress(const wchar_t *path) {
  if (testing || !load.n)
    return false;
  FILE *out = _wfopen(path, L"wb");
  if (!out)
    return false;
  fprintf(out,
          "mode,target_seconds,intensity_pct,threads,limit_c,initial_cpu_sensor,initial_gpu_sensor,"
          "errors,outcome,elapsed_s,cpu_batches,memory_passes,gpu_batches,cpu_c,gpu_c\r\n");
  char outcome[512] = {};
  WideCharToMultiByte(CP_UTF8, 0, load.state, -1, outcome, sizeof(outcome), nullptr, nullptr);
  for (int i = 0; i < load.n; ++i) {
    auto &row = load.rows[i];
    fprintf(out, "%ls,%d,%d,%d,%d,%d,%d,%ld,\"%s\",%.3f,%ld,%ld,%ld,", modes[load.mode],
            load.seconds, load.intensity, load.threads, load.limit, load.coverage & 1,
            (load.coverage >> 1) & 1, stressErrors(), outcome, row.elapsed, row.count[0],
            row.count[1], row.count[2]);
    if (row.cpu)
      fprintf(out, "%d", row.cpu);
    fputc(',', out);
    if (row.gpu)
      fprintf(out, "%d", row.gpu);
    fputs("\r\n", out);
  }
  bool ok = !ferror(out);
  return fclose(out) == 0 && ok;
}
