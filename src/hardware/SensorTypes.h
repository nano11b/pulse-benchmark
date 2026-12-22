#pragma once
#include <math.h>
#include <stdint.h>
#include <wchar.h>

namespace telemetry {
constexpr int maxThreads = 256;
constexpr unsigned maxAgeMs = 4000;

// Per-category membership matters. Losing a hot sensor must not be hidden by a second,
// cooler one on the same device. LHM identifiers are unique within the provider.
struct Temperature {
  int value = 0;
  uint64_t sources[128] = {};
  int count = 0;
  bool invalid = false;

  void add(const wchar_t *id, double celsius) {
    if (!(celsius > 0 && celsius < 200) || count == 128) {
      invalid = true;
      return;
    }
    uint64_t key = 14695981039346656037ULL;
    for (; *id; ++id)
      key = (key ^ unsigned(*id)) * 1099511628211ULL;
    sources[count++] = key;
    int rounded = (int)ceil(celsius);
    if (rounded > value)
      value = rounded;
  }
  int reading() const { return invalid ? 0 : value; }
  bool retains(const Temperature &previous) const {
    if (!previous.reading())
      return true;
    if (!reading())
      return false;
    for (int i = 0; i < previous.count; ++i) {
      int j = 0;
      while (j < count && previous.sources[i] != sources[j])
        ++j;
      if (j == count)
        return false;
    }
    return true;
  }
};

struct Sensors {
  Temperature cpu, gpu;
  double cpuMHz = -1, gpuMHz = -1, gpuLoad = -1, vramMiB = -1, cpuW = -1, gpuW = -1, fanRPM = -1;

  // Provider strings are normalized to lower case by the platform adapter.
  void add(const wchar_t *id, const wchar_t *kind, const wchar_t *name, double value) {
    bool processor = wcsstr(id, L"cpu/") != nullptr,
         graphics = wcsstr(id, L"/gpu") != nullptr || wcsstr(id, L"gpu/") != nullptr;
    auto peak = [value](double &field, double upper) {
      if (value >= 0 && value <= upper && value > field)
        field = value;
    };
    if (!wcscmp(kind, L"temperature")) {
      if (processor)
        cpu.add(id, value);
      if (graphics)
        gpu.add(id, value);
    } else if (!wcscmp(kind, L"clock") && value > 0 && wcsstr(name, L"core")) {
      if (processor)
        peak(cpuMHz, 20000);
      if (graphics)
        peak(gpuMHz, 20000);
    } else if (!wcscmp(kind, L"load") && graphics && !wcscmp(name, L"gpu core"))
      peak(gpuLoad, 100);
    else if (!wcscmp(kind, L"smalldata") && graphics &&
             (!wcscmp(name, L"gpu memory used") || !wcscmp(name, L"gpu memory dedicated used")))
      peak(vramMiB, 1048576);
    else if (!wcscmp(kind, L"power")) {
      if (processor && !wcscmp(name, L"cpu package"))
        peak(cpuW, 5000);
      if (graphics && (!wcscmp(name, L"gpu package") || !wcscmp(name, L"gpu power")))
        peak(gpuW, 5000);
    } else if (!wcscmp(kind, L"fan"))
      peak(fanRPM, 100000);
  }
};

constexpr unsigned workloads[] = {1, 2, 4, 7, 3, 5, 6};
inline bool selected(int mode, int device) {
  return mode >= 0 && mode < 7 && device >= 0 && device < 3 && (workloads[mode] & (1u << device));
}
inline int required(int mode) {
  return ((selected(mode, 0) || selected(mode, 1)) ? 1 : 0) | (selected(mode, 2) ? 2 : 0);
}
inline bool fresh(uint64_t current, uint64_t started) {
  return started && current >= started && current - started < maxAgeMs;
}
inline int protection(int mask, int limit, const Sensors &current, const Sensors &previous) {
  if (((mask & 1) && current.cpu.value >= limit) || ((mask & 2) && current.gpu.value >= limit))
    return 4;
  if (((mask & 1) && !current.cpu.retains(previous.cpu)) ||
      ((mask & 2) && !current.gpu.retains(previous.gpu)))
    return 5;
  return 0;
}
inline double utilization(uint64_t total, uint64_t idle, uint64_t lastTotal, uint64_t lastIdle) {
  if (!lastTotal || total <= lastTotal || idle < lastIdle || idle - lastIdle > total - lastTotal)
    return -1;
  return 100. * (1. - double(idle - lastIdle) / double(total - lastTotal));
}
inline double rate(uint64_t current, uint64_t last, double dt) {
  return dt > 0 && current >= last ? (current - last) / 1e6 / dt : -1;
}
struct Summary {
  double lo = -1, mean = -1, high = -1;
  int count = 0;
  void add(double value) {
    if (!(value >= 0 && value < 1e20))
      return;
    if (count == 0 || value < lo)
      lo = value;
    if (value > high)
      high = value;
    mean += (value - mean) / ++count;
  }
};
} // namespace telemetry
