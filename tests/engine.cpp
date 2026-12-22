#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <emmintrin.h>

// Kernel host adapters. Only CPU batches and the random generator run here.
using BYTE = unsigned char;
using u32 = uint32_t;
using u64 = uint64_t;
constexpr int MiB = 1024 * 1024;
static bool stopped() { return false; }
static double now() { return 0; }
struct Pages {
  BYTE *ptr = nullptr;
  explicit Pages(size_t) {}
};
#include "../Kernels.h"
#include "../src/benchmarks/WorkloadMath.h"

int main() {
  using namespace workload;
  assert(memory(4, 1) == 0); // simulated allocation failure
  uint32_t seed = integerSeed;
  assert(cpuBatch(true, seed) == 131072 && seed == integerAnswer);
  unsigned shifts = 0;
  for (int i = 0; i < 128 && shifts != 0xffff; ++i) {
    const auto iterations = cpuBatch(false, seed);
    assert(correctIterations(seed, iterations));
    assert(!correctIterations(seed, iterations + 1));
    shifts |= 1u << (seed & 15);
  }
  assert(shifts == 0xffff);
  int counts[] = {1, 3, 64, 95, 256};
  for (int n : counts) {
    assert(partition(MiB, 0, n) == 0 && partition(MiB, n, n) == MiB);
    for (int i = 0; i < n; ++i) {
      size_t a = partition(MiB, i, n), b = partition(MiB, i + 1, n);
      assert(a % 64 == 0 && b > a && b <= MiB);
    }
  }
  alignas(64) static uint32_t data[2 * MiB / 4];
  assert(!makeCycle(data, sizeof(data), [] { return true; }));
  assert(!makeCycle(data, 63, [] { return false; }));
  assert(makeCycle(data, sizeof(data), [] { return false; }));
  uint32_t index = 0;
  for (size_t j = 0; j < sizeof(data) / 64; ++j) {
    assert(index % 16 == 0 && index < sizeof(data) / 4);
    assert(!j || index);
    index = data[index];
  }
  assert(!index);
  assert(readLines((BYTE *)data, sizeof(data), true) ==
         readLines((BYTE *)data, sizeof(data), false));
  float a[elements], b[elements], scalar[elements], simd[elements];
  for (int i = 0; i < elements; ++i) {
    a[i] = (i % 9) - 4;
    b[i] = (i % 5) - 2;
  }
  multiply(a, b, scalar, false);
  multiply(a, b, simd, true);
  assert(!memcmp(scalar, simd, sizeof(scalar)) && scalar[0] != 0);
  assert(!canCreate(1024, blockSize * 1032 - 1, 512, 1));
  assert(canCreate(1024, blockSize * 1032, 4096, 32));
  assert(!canCreate(-1, UINT64_MAX, 512, 1));
  assert(!canCreate(1, UINT64_MAX, 8192, 1));
  assert(!canCreate(1, UINT64_MAX, 4096, 33));
  stamp(data, 1023, false);
  assert(intact(data, 1023, false) && !intact(data, 1022, false) && !intact(data, 1023, true));
  data[1023] ^= 1;
  assert(!intact(data, 1023, false));
  puts("CPU, memory, storage and cancellation fixtures passed");
}
