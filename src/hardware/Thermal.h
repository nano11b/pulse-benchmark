#pragma once
#include "SensorTypes.h"

bool readSensors(telemetry::Sensors &);
static constexpr UINT TEMPS = WM_APP + 6, STRESS_DONE = WM_APP + 7;
static constexpr int durations[] = {15, 60, 300, 900};
static const wchar_t *modes[] = {L"CPU",       L"Memory",    L"GPU",      L"Combined",
                                 L"CPU + RAM", L"CPU + GPU", L"RAM + GPU"};
struct LoadPoint {
  double elapsed;
  long count[3];
  int cpu, gpu;
};
struct LoadReport {
  int mode, seconds, limit, n, peakCPU, peakGPU, intensity, threads, coverage;
  int outcome; // 0 incomplete, 1 completed, 2 cancelled, 3 failed, 4 thermal stop, 5 sensor loss
  double began;
  LoadPoint rows[1850];
  wchar_t state[124];
} load;
static bool testing, armed;
static int stressIntensity = 100, mode, durationIndex, threshold = 85, cpuTemp, gpuTemp;
static volatile LONG batches[3], failure, mismatchCount;
static volatile LONG seeds[] = {123456789, 78434113, 19088743, 4444499};
static bool wants(int m, int i) { return telemetry::selected(m, i); }
static int needed(int m) { return telemetry::required(m); }
static int sensors() { return (cpuTemp ? 1 : 0) | (gpuTemp ? 2 : 0); }
static LONG stressErrors() { return InterlockedCompareExchange(&mismatchCount, 0, 0); }
static void halt(int reason) {
  if (reason >= 1 && reason <= 3)
    InterlockedIncrement(&mismatchCount);
  InterlockedCompareExchange(&failure, reason, 0);
  InterlockedExchange(&cancel, 1);
}

// The worker watchdog enforces loss of a covered source independently of
// WM_TIMER. Publishing a snapshot also checks the limit under this lock.
namespace telemetry {
static SRWLOCK lock = SRWLOCK_INIT;
struct Guard {
  Guard() { AcquireSRWLockExclusive(&lock); }
  ~Guard() { ReleaseSRWLockExclusive(&lock); }
};
static Sensors published, display;
static ULONGLONG startedAt, lastPoll;
static HANDLE pending;
static int watching, watchLimit;
static bool shuttingDown;
static void publish(const Sensors &value, ULONGLONG began) {
  if (watching) {
    int reason = protection(watching, watchLimit, value, published);
    if (reason)
      halt(reason);
  }
  published = value;
  startedAt = began;
}
static void expire() {
  if (startedAt && !fresh(GetTickCount64(), startedAt))
    publish({}, 0);
}
static unsigned __stdcall probe(void *owner) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  Sensors next;
  const auto began = GetTickCount64();
  bool ok = readSensors(next);
  Guard guard;
  if (!shuttingDown) {
    expire();
    if (ok && fresh(GetTickCount64(), began))
      publish(next, began);
    else
      publish({}, 0);
    PostMessageW((HWND)owner, TEMPS, 0, 0);
  }
  return 0;
}
static void pollSensors() {
  const auto time = GetTickCount64();
  if (pending) {
    if (WaitForSingleObject(pending, 0) != WAIT_OBJECT_0)
      return;
    CloseHandle(pending);
    pending = nullptr;
  }
  if (lastPoll && time - lastPoll < 950)
    return;
  lastPoll = time;
  pending = (HANDLE)_beginthreadex(nullptr, 0, probe, win, 0, nullptr);
}
static void updateView() {
  expire();
  display = published;
  cpuTemp = display.cpu.reading();
  gpuTemp = display.gpu.reading();
}
} // namespace telemetry
static void receiveSensors() {
  telemetry::Guard guard;
  telemetry::updateView();
}
static void shutdownDiskCounters();
static void shutdownSensors() {
  shutdownDiskCounters();
  {
    telemetry::Guard guard;
    telemetry::shuttingDown = true;
  }
  if (telemetry::pending) {
    // ConnectServer can outlive its provider. Do not hold UI shutdown hostage.
    WaitForSingleObject(telemetry::pending, 200);
    CloseHandle(telemetry::pending);
    telemetry::pending = nullptr;
  }
}
static void loadSample() {
  double elapsed = now() - load.began;
  if (load.n > 1 && (elapsed - load.rows[load.n - 1].elapsed < .35 || load.n == 1850))
    load.n--;
  auto &pt = load.rows[load.n++];
  pt.elapsed = elapsed;
  for (int i = 0; i < 3; i++)
    pt.count[i] = InterlockedCompareExchange(batches + i, 0, 0);
  pt.cpu = cpuTemp;
  pt.gpu = gpuTemp;
  if (cpuTemp > load.peakCPU)
    load.peakCPU = cpuTemp;
  if (gpuTemp > load.peakGPU)
    load.peakGPU = gpuTemp;
}
static bool beforeEnd() { return !stopped() && now() - load.began < load.seconds; }
static void throttle(double started) {
  if (load.intensity >= 100)
    return;
  double resume = started + (now() - started) * 100. / load.intensity;
  while (beforeEnd() && now() < resume)
    Sleep((DWORD)fmin(10., fmax(1., (resume - now()) * 1000)));
}
static unsigned __stdcall burnCpu(void *arg) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  if (sys.groups > 1) {
    uintptr_t index = (uintptr_t)arg;
    for (WORD g = 0; g < sys.groups; ++g) {
      DWORD count = GetActiveProcessorCount(g);
      if (index < count) {
        GROUP_AFFINITY affinity = {};
        affinity.Group = g;
        affinity.Mask = 1ULL << index;
        if (!SetThreadGroupAffinity(GetCurrentThread(), &affinity, nullptr)) {
          halt(6);
          return 0;
        }
        break;
      }
      index -= count;
    }
  }
  constexpr u32 answers[] = {1541073153u, 893471810u, 163887794u, 2781301672u};
  while (beforeEnd()) {
    const double started = now();
    do {
      u32 a = seeds[0], b = seeds[1], c = seeds[2], d = seeds[3];
      for (int i = 0; i < 131072; i++) {
        random32(a);
        random32(b);
        random32(c);
        random32(d);
      }
      if (a != answers[0] || b != answers[1] || c != answers[2] || d != answers[3]) {
        halt(1);
        return 0;
      }
      InterlockedIncrement(batches);
    } while (beforeEnd() && now() - started < .015);
    throttle(started);
  }
  return 0;
}
static unsigned __stdcall burnRam(void *) {
  Pages memory(128 * MiB);
  if (!memory.ptr) {
    halt(6);
    return 0;
  }
  auto p = (volatile u32 *)memory.ptr;
  u32 salt = 0x55555555;
  while (beforeEnd()) {
    const double started = now();
    for (u32 i = 0; i < 32 * MiB; i++) {
      if (!(i & 65535) && !beforeEnd())
        return 0;
      p[i] = (i * 2654435761u) ^ salt;
    }
    for (u32 i = 0; i < 32 * MiB; i++) {
      if (!(i & 65535) && !beforeEnd())
        return 0;
      if (p[i] != ((i * 2654435761u) ^ salt)) {
        halt(2);
        return 0;
      }
    }
    random32(salt);
    InterlockedIncrement(batches + 1);
    throttle(started);
  }
  return 0;
}
