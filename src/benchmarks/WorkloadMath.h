#pragma once
#include <stdint.h>
#include <stddef.h>
#include <emmintrin.h>

// Pure helpers shared with the fixture tests. Include Kernels.h first.
namespace workload {
constexpr uint32_t integerSeed = 123456789, integerAnswer = 1541073153;

// Independent scalar double reference counts, one per possible viewport shift.
// The Windows x64 build uses IEEE double without fast-math or contraction.
inline bool correctIterations(uint32_t input, uint64_t count) {
  constexpr uint32_t expected[16] = {501235, 501100, 501386, 501248, 501509, 501321,
                                     501367, 501332, 501230, 501216, 500929, 500886,
                                     501327, 501004, 500881, 501142};
  return count == expected[input & 15];
}

inline size_t partition(size_t bytes, int worker, int workers) {
  // Last partition takes the last cache line even for non-divisible splits.
  return (bytes / 64 * worker / workers) * 64;
}

template <typename Cancel> bool makeCycle(uint32_t *chain, size_t bytes, Cancel cancelled) {
  if (!chain || !bytes || bytes % 64 || bytes / 4 > UINT32_MAX)
    return false;
  // Insert after an existing line, preserving exactly one cycle at every step.
  uint32_t seed = 4637;
  chain[0] = 0;
  for (uint32_t i = 1; i < bytes / 64; ++i) {
    if (!(i & 16383) && cancelled())
      return false;
    uint32_t p = (random32(seed) % i) * 16;
    chain[16 * i] = chain[p];
    chain[p] = 16 * i;
  }
  return !cancelled();
}

inline uint32_t readLines(const unsigned char *data, size_t bytes, bool simd) {
  if (!simd) {
    const volatile uint32_t *src = (const volatile uint32_t *)data;
    uint32_t sum = 0;
    for (size_t i = 0; i < bytes / 4; ++i)
      sum += src[i];
    return sum;
  }
  const volatile __m128i *src = (const volatile __m128i *)data;
  __m128i x = _mm_setzero_si128(), y = x;
  for (size_t i = 0; i < bytes / 16; i += 2) {
    x = _mm_add_epi32(x, src[i]);
    y = _mm_add_epi32(y, src[i + 1]);
  }
  x = _mm_add_epi32(x, y);
  x = _mm_add_epi32(x, _mm_srli_si128(x, 8));
  return (uint32_t)_mm_cvtsi128_si32(_mm_add_epi32(x, _mm_srli_si128(x, 4)));
}

constexpr int matrixSide = 64, elements = matrixSide * matrixSide;
inline void multiply(const float *a, const float *b, float *out, bool simd) {
  for (int i = 0; i < matrixSide; ++i) {
    for (int j = 0; j < matrixSide; j += simd ? 4 : 1) {
      if (simd) {
        __m128 v = _mm_setzero_ps();
        for (int k = 0; k < matrixSide; ++k)
          v = _mm_add_ps(v, _mm_mul_ps(_mm_set1_ps(a[i * matrixSide + k]),
                                       _mm_loadu_ps(&b[k * matrixSide + j])));
        _mm_storeu_ps(&out[i * matrixSide + j], v);
      } else {
        float sum = 0.f;
        for (int k = 0; k < matrixSide; ++k)
          sum += a[i * matrixSide + k] * b[k * matrixSide + j];
        out[i * matrixSide + j] = sum;
      }
    }
  }
}

constexpr uint64_t blockSize = 4194304;
constexpr uint32_t pageSize = 4096;
inline bool canCreate(int blocks, uint64_t available, uint32_t sectorSize, int depth) {
  return blocks > 0 && blocks <= 1024 && depth >= 1 && depth <= 32 && sectorSize &&
         pageSize % sectorSize == 0 && available >= blockSize * (blocks + 8);
}
inline uint32_t marker(uint32_t page, bool modified) {
  return (page * 2654435761u) ^ (modified ? 0xf913d529u : 0x477aabceu);
}
inline void stamp(uint32_t *buffer, uint32_t page, bool modified) {
  buffer[0] = marker(page, modified);
  buffer[pageSize / 4 - 1] = ~buffer[0];
}
inline bool intact(const uint32_t *buffer, uint32_t page, bool modified) {
  return buffer[0] == marker(page, modified) && buffer[pageSize / 4 - 1] == ~buffer[0];
}
} // namespace workload
