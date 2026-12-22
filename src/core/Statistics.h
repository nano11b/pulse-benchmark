#pragma once
#include "Model.h"
#include <math.h>

namespace stats {
struct Distribution {
  double sorted[MaxPasses] = {};
  int count = 0, outliers = 0;
  double mean = 0, sd = 0, cv = 0, median = 0;
  double percentile(double p) const {
    if (!count || !(p >= 0 && p <= 1))
      return 0;
    double f = p * (count - 1);
    int i = (int)f;
    return i == count - 1 ? sorted[i] : sorted[i] + (sorted[i + 1] - sorted[i]) * (f - i);
  }
  bool unstable() const { return count >= 3 && (cv > 5 || outliers); }
};
inline Distribution describe(const double *x, int n) {
  Distribution d;
  if (n < 1 || n > MaxPasses)
    return d;
  double ss = 0;
  for (int i = 0; i < n; ++i) {
    double v = x[i];
    if (!isfinite(v) || v <= 0)
      return {};
    int j = i;
    while (j && d.sorted[j - 1] > v) {
      d.sorted[j] = d.sorted[j - 1];
      --j;
    }
    d.sorted[j] = v;
    double delta = v - d.mean;
    d.mean += delta / ++d.count;
    ss += delta * (v - d.mean);
  }
  d.median = d.percentile(.5);
  d.sd = n > 1 ? sqrt(ss / (n - 1)) : 0;
  d.cv = 100 * d.sd / d.mean;
  if (n >= 5) {
    double lo = d.percentile(.25), hi = d.percentile(.75), fence = 1.5 * (hi - lo);
    for (int i = 0; i < n; ++i)
      if (x[i] < lo - fence || x[i] > hi + fence)
        ++d.outliers;
  }
  return d;
}
inline const wchar_t *mismatch(const Entry &a, const Entry &b) {
  const Plan &p = a.config, &q = b.config;
  if (a.method != b.method)
    return L"Different benchmark methods";
  if (p.profile != q.profile)
    return L"Different profiles";
  if (p.passes != q.passes || p.seconds != q.seconds)
    return L"Different sampling windows";
  if (p.profile == 3 && p.threads != q.threads)
    return L"Different worker counts";
  if (p.memoryMiB != q.memoryMiB || p.memoryThreads != q.memoryThreads)
    return L"Different memory settings";
  if (p.queueDepth != q.queueDepth || p.blocks != q.blocks)
    return L"Different disk settings";
  for (int i = 0; i < N; i++)
    if (selected(p, i) != selected(q, i))
      return L"Different test selections";
  return nullptr;
}
inline double ratio(const Entry &a, const Entry &b, int i) {
  if (i < 0 || i >= N || !(a.score[i] > 0 && b.score[i] > 0) || mismatch(a, b))
    return 0;
  return i == 7 ? b.score[i] / a.score[i] : a.score[i] / b.score[i];
}
inline double points(const Entry &a, const Entry &b, int group = -1) {
  if (group < -1 || group > 3)
    return 0;
  double sum = 0;
  int n = group < 0 ? 4 : beginAt[group + 1] - beginAt[group];
  for (int j = 0; j < n; j++) {
    double v = group < 0 ? points(a, b, j) / 1000. : ratio(a, b, beginAt[group] + j);
    if (!(v > 0) || !isfinite(v))
      return 0;
    sum += log(v);
  }
  return 1000. * exp(sum / n);
}
} // namespace stats
