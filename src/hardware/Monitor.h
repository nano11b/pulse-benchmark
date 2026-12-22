#pragma once
#include <winternl.h>
#include <pdh.h>

struct Reading {
  double cpu = -1, ram = -1, read = -1, write = -1;
  double cpuC = -1, gpuC = -1, cpuMHz = -1, gpuMHz = -1, gpuLoad = -1, vramMiB = -1, cpuW = -1,
         gpuW = -1, fanRPM = -1;
  double diskRead = -1, diskWrite = -1, stamp = 0;
  int phase = 0;
  wchar_t drive = 0;
};
static Reading readings[601];
static int samples;
static int logicalCount;
static double logicalLoad[telemetry::maxThreads];
static double monitorCostMs;
static u64 ticks(FILETIME t) { return ((u64)t.dwHighDateTime << 32) | t.dwLowDateTime; }

namespace telemetry {
struct DiskSample {
  wchar_t letter = 0;
  double read = -1, write = -1;
  ULONGLONG time = 0;
};
static HANDLE stopDisk, diskThread;
static DiskSample disk;
static wchar_t requestedDrive;

// PDH can block on a broken counter provider. Neither rendering nor thermal
// checks should depend on its responsiveness.
static unsigned __stdcall diskWorker(void *) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  HMODULE dll = LoadLibraryExW(L"pdh.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!dll)
    return 0;
  auto open = (decltype(&PdhOpenQueryW))GetProcAddress(dll, "PdhOpenQueryW");
  auto add = (decltype(&PdhAddEnglishCounterW))GetProcAddress(dll, "PdhAddEnglishCounterW");
  auto collect = (decltype(&PdhCollectQueryData))GetProcAddress(dll, "PdhCollectQueryData");
  auto read =
      (decltype(&PdhGetFormattedCounterValue))GetProcAddress(dll, "PdhGetFormattedCounterValue");
  auto close = (decltype(&PdhCloseQuery))GetProcAddress(dll, "PdhCloseQuery");
  if (open && add && collect && read && close) {
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER counters[2] = {};
    wchar_t activeDrive = 0;
    do {
      DiskSample next;
      {
        Guard guard;
        next.letter = requestedDrive;
      }
      next.time = GetTickCount64();
      if (activeDrive != next.letter) {
        if (query)
          close(query);
        query = nullptr;
        activeDrive = next.letter;
        if (next.letter && !open(nullptr, 0, &query)) {
          for (int j = 0; j < 2; j++) {
            wchar_t path[120];
            fmt(path, 120, L"\\LogicalDisk(%lc:)\\Disk %ls Bytes/sec", activeDrive,
                j ? L"Write" : L"Read");
            if (add(query, path, 0, &counters[j]))
              counters[j] = nullptr;
          }
        }
      }
      if (query && !collect(query)) {
        for (int j = 0; j < 2; j++) {
          PDH_FMT_COUNTERVALUE value = {};
          if (counters[j] &&
              !read(counters[j], PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &value) &&
              value.CStatus <= 1 && value.doubleValue >= 0 && value.doubleValue < 1e15)
            (j ? next.write : next.read) = value.doubleValue / MiB;
        }
      }
      {
        Guard guard;
        disk = next;
      }
    } while (WaitForSingleObject(stopDisk, 1000) == WAIT_TIMEOUT);
    if (query)
      close(query);
  }
  FreeLibrary(dll);
  return 0;
}
static void readDisk(Reading &r) {
  if (!diskThread && sys.diskLetter) {
    if (!stopDisk)
      stopDisk = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (stopDisk)
      diskThread = (HANDLE)_beginthreadex(NULL, 0, diskWorker, NULL, 0, NULL);
  }
  Guard guard;
  r.drive = requestedDrive = sys.diskLetter;
  if (r.drive && r.drive == disk.letter && fresh(GetTickCount64(), disk.time)) {
    r.diskRead = disk.read;
    r.diskWrite = disk.write;
  }
}

static double sampleLogical() {
  static SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION previous[maxThreads];
  static int lastCount;
  SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION counters[maxThreads];
  auto query = (decltype(&NtQuerySystemInformation))GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                                                                   "NtQuerySystemInformation");
  ULONG length = 0;
  logicalCount = 0;
  if (sys.logical > maxThreads || !query ||
      query(SystemProcessorPerformanceInformation, counters, sizeof(counters), &length) < 0 ||
      length != sys.logical * sizeof(*counters)) {
    lastCount = 0;
    return -1;
  }
  logicalCount = sys.logical;
  Summary all;
  for (int i = 0; i < logicalCount; ++i) {
    auto &v = counters[i], &p = previous[i];
    double usage =
        lastCount == logicalCount
            ? utilization(v.KernelTime.QuadPart + v.UserTime.QuadPart, v.IdleTime.QuadPart,
                          p.KernelTime.QuadPart + p.UserTime.QuadPart, p.IdleTime.QuadPart)
            : -1;
    logicalLoad[i] = usage;
    all.add(usage);
    p = v;
  }
  lastCount = logicalCount;
  return all.count == logicalCount ? all.mean : -1;
}
static HMODULE powerLibrary;
static bool triedPower;
static double currentClock() {
  // Windows returns one PROCESSOR_POWER_INFORMATION per logical processor.
  struct Clock {
    ULONG number, maxMHz, currentMHz, limitMHz, maxIdle, idle;
  };
  using Call = LONG(WINAPI *)(POWER_INFORMATION_LEVEL, PVOID, ULONG, PVOID, ULONG);
  if (!triedPower) {
    triedPower = true;
    powerLibrary = LoadLibraryExW(L"powrprof.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  }
  auto call = powerLibrary ? (Call)GetProcAddress(powerLibrary, "CallNtPowerInformation") : nullptr;
  Clock clocks[maxThreads] = {};
  if (!call || sys.logical > maxThreads ||
      call(ProcessorInformation, NULL, 0, clocks, sizeof(clocks)))
    return -1;
  double peak = -1;
  for (int i = 0; i < sys.logical; ++i)
    if (clocks[i].currentMHz && clocks[i].currentMHz <= 20000)
      peak = fmax(peak, clocks[i].currentMHz);
  return peak;
}
} // namespace telemetry
static void shutdownDiskCounters() {
  if (telemetry::powerLibrary)
    FreeLibrary(telemetry::powerLibrary);
  if (telemetry::stopDisk) {
    SetEvent(telemetry::stopDisk);
    bool done =
        !telemetry::diskThread || WaitForSingleObject(telemetry::diskThread, 200) == WAIT_OBJECT_0;
    if (telemetry::diskThread)
      CloseHandle(telemetry::diskThread);
    if (done)
      CloseHandle(telemetry::stopDisk);
  }
}
static void monitorTick() {
  receiveSensors();
  telemetry::pollSensors();
  if (testing)
    loadSample();
}

static void sampleSystem() {
  static u64 lastIdle, lastTotal, rd, wr;
  static double prev;
  static unsigned sampled;
  FILETIME i, k, u;
  IO_COUNTERS io = {};
  MEMORYSTATUSEX mem = {};
  mem.dwLength = sizeof(mem);
  Reading r;
  r.stamp = now();
  r.phase = testing ? 3 : rendering ? 2 : busy ? 1 : 0;
  r.cpu = telemetry::sampleLogical();
  if (sys.groups <= 1 && GetSystemTimes(&i, &k, &u)) {
    u64 total = ticks(k) + ticks(u), idle = ticks(i);
    r.cpu = telemetry::utilization(total, idle, lastTotal, lastIdle);
    lastIdle = idle;
    lastTotal = total;
  }
  if (GlobalMemoryStatusEx(&mem) && mem.ullTotalPhys)
    r.ram = 100. * (1. - double(mem.ullAvailPhys) / mem.ullTotalPhys);
  if (GetProcessIoCounters(GetCurrentProcess(), &io)) {
    if (prev) {
      r.read = telemetry::rate(io.ReadTransferCount, rd, r.stamp - prev);
      r.write = telemetry::rate(io.WriteTransferCount, wr, r.stamp - prev);
    }
    prev = r.stamp;
    rd = io.ReadTransferCount;
    wr = io.WriteTransferCount;
  }
  receiveSensors();
  const auto &s = telemetry::display;
  if (cpuTemp)
    r.cpuC = cpuTemp;
  if (gpuTemp)
    r.gpuC = gpuTemp;
  r.cpuMHz = s.cpuMHz > 0 ? s.cpuMHz : telemetry::currentClock();
  r.gpuMHz = s.gpuMHz;
  r.gpuLoad = s.gpuLoad;
  r.vramMiB = s.vramMiB;
  r.cpuW = s.cpuW;
  r.gpuW = s.gpuW;
  r.fanRPM = s.fanRPM;
  telemetry::readDisk(r);
  if (samples == 601) {
    memmove(readings, readings + 1, 600 * sizeof(Reading));
    --samples;
  }
  readings[samples++] = r;
  monitorCostMs += (1000 * (now() - r.stamp) - monitorCostMs) / ++sampled;
}
static int monitorFirst(int seconds) {
  int i = 0;
  if (samples)
    while (i < samples - 1 && readings[samples - 1].stamp - readings[i].stamp > seconds + .01)
      ++i;
  return i;
}
static bool monitorStats(double Reading::*field, int seconds, double &lo, double &mean,
                         double &high) {
  telemetry::Summary values;
  for (int i = monitorFirst(seconds); i < samples; ++i)
    values.add(readings[i].*field);
  lo = values.lo;
  mean = values.mean;
  high = values.high;
  return values.count != 0;
}
static bool exportMonitor(const wchar_t *path) {
  if (!samples)
    return false;
  FILE *out = _wfopen(path, L"wb");
  if (!out)
    return false;
  fprintf(out, "seconds,phase,cpu_pct,ram_pct,process_read_MB_s,process_write_MB_s,cpu_c,gpu_c,cpu_"
               "MHz,gpu_MHz,gpu_load_pct,vram_MiB,cpu_W,gpu_W,fan_rpm,volume_read_MiB_s,volume_"
               "write_MiB_s,drive\r\n");
  const char *phase[] = {"idle", "suite", "orbit", "stress"};
  for (int i = 0; i < samples; ++i) {
    auto &r = readings[i];
    fprintf(out, "%.4f,%s", r.stamp - readings[0].stamp, phase[r.phase]);
    const double values[] = {r.cpu,  r.ram,    r.read,   r.write,    r.cpuC,
                             r.gpuC, r.cpuMHz, r.gpuMHz, r.gpuLoad,  r.vramMiB,
                             r.cpuW, r.gpuW,   r.fanRPM, r.diskRead, r.diskWrite};
    for (double value : values) {
      fputc(',', out);
      if (value >= 0)
        fprintf(out, "%.4f", value);
    }
    fprintf(out, ",%c\r\n", r.drive ? (char)r.drive : ' ');
  }
  bool ok = !ferror(out);
  return fclose(out) == 0 && ok;
}
