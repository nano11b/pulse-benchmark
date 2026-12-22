#pragma once
#include <math.h>
#include <stdlib.h>

namespace orbit {
inline bool validTarget(int width, int height, int quality) {
  return width >= 320 && width <= 7680 && height >= 240 && height <= 4320 &&
         width * height <= 33177600 && quality >= 0 && quality <= 2;
}

inline int byDuration(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

// Slow-tail estimates need at least one full tail sample.
inline double lowFps(const double *sorted, int count, int divisor) {
  if (count < divisor)
    return 0;
  int tail = (count + divisor - 1) / divisor;
  double total = 0;
  for (int i = count - tail; i < count; ++i)
    total += sorted[i];
  return 1000. * tail / total;
}

// Keep the raw sequence intact for the timeline, including hitches.
template <typename Report> bool summarize(Report &out) {
  int count = out.frames;
  if (count <= 0 || (size_t)count > sizeof(out.ms) / sizeof(out.ms[0]))
    return false;
  auto sorted = (double *)malloc(sizeof(double) * count);
  if (!sorted)
    return false;
  double total = 0;
  for (int i = 0; i < count; ++i) {
    sorted[i] = out.ms[i];
    total += sorted[i];
    if (!isfinite(total) || !(sorted[i] > 0.)) {
      free(sorted);
      return false;
    }
  }
  qsort(sorted, count, sizeof(double), byDuration);
  out.elapsed = total / 1000.;
  out.mean = total / count;
  out.fps = count / out.elapsed;
  out.p50 = sorted[(count * 50 - 1) / 100];
  out.p95 = sorted[(count * 95 - 1) / 100];
  out.slow = sorted[(count * 99 - 1) / 100];
  out.p999 = count >= 1000 ? sorted[(count * 999 - 1) / 1000] : 0;
  out.peak = sorted[count - 1];
  out.low = lowFps(sorted, count, 100);
  out.low01 = lowFps(sorted, count, 1000);
  out.stutters = 0;
  const double threshold = fmax(33.333333333333336, 2 * out.p50);
  for (int i = count - 1; i >= 0 && sorted[i] > threshold; --i)
    ++out.stutters;
  free(sorted);
  return isfinite(out.fps) && out.fps > 0;
}
} // namespace orbit
