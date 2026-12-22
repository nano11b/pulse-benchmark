#pragma once
#include <stdint.h>
constexpr int N = 12, MaxPasses = 9;
static const wchar_t *groups[] = {L"Processor", L"Graphics", L"Memory", L"Storage"};
static const int beginAt[] = {0, 3, 4, 8, 12};
static const wchar_t *jobs[] = {
    L"Single thread", L"Multi-thread", L"Integer mix", L"Shader compute",  L"Read",
    L"Write",         L"Copy",         L"Latency",     L"Sequential read", L"Sequential write",
    L"4 KiB read",    L"4 KiB write"};
static const wchar_t *units[] = {L"M iter/s", L"M iter/s", L"M ops/s", L"M vectors/s",
                                 L"GB/s",     L"GB/s",     L"GB/s",    L"ns",
                                 L"MB/s",     L"MB/s",     L"IOPS",    L"IOPS"};
static int groupOf(int i) { return i < 3 ? 0 : i < 4 ? 1 : i < 8 ? 2 : 3; }
struct Plan {
  bool enabled[4];
  int passes, blocks;
  double seconds;
  int threads, memoryMiB, memoryThreads, queueDepth, profile;
  bool tests[N];
};
static inline Plan preset(int profile, int threads) {
  Plan p = {{true, true, true, true},
            profile == 0 || profile == 4 ? 1
            : profile == 2               ? 5
                                         : 3,
            profile == 2 ? 128 : 32,
            profile == 2 ? 2. : 1.,
            threads,
            profile == 4 ? 64 : 128,
            1,
            1,
            profile,
            {}};
  for (bool &t : p.tests)
    t = true;
  return p;
}
static inline bool selected(const Plan &p, int i) { return p.enabled[groupOf(i)] && p.tests[i]; }
struct Settings {
  int theme = 0, profile = 1, retention = 100, intervalMs = 1000, rangeSeconds = 60;
  Plan custom = preset(3, 1);
  bool reducedMotion = false, sound = false, localHistory = false;
  wchar_t folder[260] = {};
};
struct Entry {
  wchar_t date[60], processor[160], gpu[160], drive;
  int passes;
  double score[N];
  int method;
  Plan config;
  wchar_t name[64], notes[200];
  bool favorite;
  double elapsed, sample[N][MaxPasses];
  int count[N];
  double storageUs[4], gpuMilliseconds, matrixGflops, cacheNs[3], gpuCopyGBs;
  bool background;
  wchar_t ram[160], os[160];
};
