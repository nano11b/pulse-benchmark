#pragma once
// Both ports supply a monotonic clock, a cancellation check and a Pages
// allocation. Keep the timed workloads identical across operating systems.
static u32 random32(u32 &x) {
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return x;
}
static volatile unsigned sink;
static u64 cpuBatch(bool integer, u32 &input) {
  if (integer) {
    for (int j = 0; j < 131072; j++)
      random32(input);
    return 131072;
  } else {
    u64 batch = 0;
    double shift = (random32(input) & 15) * .00001;
    for (int i = 0; i < 16384; i++) {
      double u = (i % 128) / 43. - 2 + shift, v = (i >> 7) / 64. - 1, x = 0, y = 0;
      int n = 0;
      while (n < 100 && x * x + y * y < 4) {
        double tmp = x * x - y * y + u;
        y = 2 * x * y + v;
        x = tmp;
        n++;
      }
      batch += n;
    }
    return batch;
  }
}
static double memory(int task, double duration) {
  const int bytes = 64 * MiB;
  Pages pages(2 * bytes);
  if (!pages.ptr)
    return 0;
  BYTE *a = pages.ptr, *b = a + bytes;
  memset(a, 42, bytes);
  memset(b, 21, bytes);
  u32 index = 0;
  if (task == 7) {
    // Insert each cache line after a random predecessor to form one cycle.
    u32 seed = 4637, *chain = (u32 *)a;
    chain[0] = 0;
    for (u32 i = 1; i < bytes / 64; i++) {
      u32 p = (random32(seed) % i) * 16;
      chain[16 * i] = chain[p];
      chain[p] = 16 * i;
    }
  }
  void *(*volatile cp)(void *, const void *, size_t) = memcpy;
  void *(*volatile fill)(void *, int, size_t) = memset;
  auto batch = [&](unsigned n) {
    if (task == 4) {
      const volatile __m128i *src = (const volatile __m128i *)((n % 2) ? a : b);
      __m128i x = _mm_setzero_si128(), y = x;
      for (int j = 0; j < bytes / 16; j += 2) {
        x = _mm_add_epi64(x, src[j]);
        y = _mm_add_epi64(y, src[j + 1]);
      }
      sink = _mm_cvtsi128_si32(_mm_add_epi64(x, y));
    } else if (task == 5)
      fill(n % 2 ? a : b, n, bytes);
    else if (task == 6)
      cp(n % 2 ? a : b, n % 2 ? b : a, bytes);
    else {
      u32 *chain = (u32 *)a;
      for (int j = 0; j < 65536; j++)
        index = chain[index];
      sink = index;
    }
  };
  batch(0);
  unsigned n = 0;
  double start = now(), dt;
  do {
    batch(++n);
    dt = now() - start;
  } while (dt < duration && !stopped());
  return task == 7 ? dt * 1e9 / (n * 65536.) : n * (double)bytes / 1e9 / dt;
}
