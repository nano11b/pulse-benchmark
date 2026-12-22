#pragma once

// Zero-initialize. Set width, height, quality, fullscreen and optional owner.
// The caller retains ownership and must wait for renderScene before reading.
struct SceneReport {
  int width, height, frames;
  double fps, low, mean, slow, ms[65536];
  wchar_t status[180];
  int quality; // 0 Balanced, 1 Performance, 2 Ultra
  bool fullscreen;
  HWND owner;
  double p50, p95, p999, low01, gpuMs, cpuMs, vramMiB, peak, elapsed;
  int stutters;
  wchar_t adapter[160];
};

bool renderScene(void *adapter, volatile LONG *stop, SceneReport &report);
