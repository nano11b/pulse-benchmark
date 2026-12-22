#include "../src/hardware/Firmware.h"
#include "../src/hardware/SensorTypes.h"
#include <assert.h>
#include <stdio.h>

using namespace telemetry;
static void overheat() {
  Sensors ok;
  ok.add(L"/intelcpu/0/temperature/1", L"temperature", L"", 60.5);
  ok.add(L"/intelcpu/0/temperature/2", L"temperature", L"", 68.1);
  ok.add(L"/gpu-nvidia/0/temperature/0", L"temperature", L"", 62.9);
  ok.add(L"/amdgpu/1/temperature/1", L"temperature", L"", 70.);
  ok.add(L"/board/0/temperature/0", L"temperature", L"", 190.);
  assert(ok.cpu.reading() == 69 && ok.gpu.reading() == 70);
  assert(protection(3, 85, ok, ok) == 0);
  Sensors hot = ok;
  hot.cpu.add(L"/intelcpu/0/temperature/3", 84.1);
  assert(protection(1, 85, hot, ok) == 4 && protection(2, 85, hot, ok) == 0);
  hot.gpu.add(L"/gpu-nvidia/0/temperature/5", 85.);
  assert(protection(2, 85, hot, ok) == 4 && protection(3, 85, hot, ok) == 4);
  assert(protection(1, 85, {}, ok) == 5 && protection(3, 85, {}, {}) == 0);
  Sensors partial = ok;
  --partial.cpu.count;
  assert(protection(1, 85, partial, ok) == 5 && protection(2, 85, partial, ok) == 0);
  assert(protection(1, 85, ok, partial) == 0);
  partial.cpu.add(L"/intelcpu/1/temperature/1", 40);
  assert(protection(1, 85, partial, ok) == 5);
  const double invalidValues[] = {-2., 0., 200., 220., NAN, INFINITY};
  for (double value : invalidValues) {
    Sensors invalid = ok;
    invalid.gpu.add(L"/gpu-amd/0/temperature/1", value);
    assert(!invalid.gpu.reading() && protection(2, 85, invalid, ok) == 5);
  }
  assert(fresh(6000, 2001) && !fresh(6000, 2000) && !fresh(0, 0) && !fresh(2000, 6000));
  int masks[] = {1, 1, 2, 3, 1, 3, 3};
  for (int i = 0; i < 7; i++)
    assert(required(i) == masks[i]);
  assert(!selected(-1, 0) && !selected(7, 1) && !selected(0, 3));
  assert(selected(4, 1) && !selected(4, 2));
  assert(selected(5, 2) && !selected(5, 1));
  assert(selected(6, 1) && !selected(6, 0));
}
static void counters() {
  assert(utilization(200, 55, 100, 30) == 75.);
  assert(utilization(100, 55, 100, 30) < 0);
  assert(utilization(100, 55, 90, 30) < 0);
  assert(utilization(300, 10, 200, 20) < 0);
  assert(utilization(200, 55, 0, 0) < 0);
  assert(rate(4000000, 1000000, 2) == 1.5 && rate(10, 11, 1) < 0 && rate(10, 9, 0) < 0);
  Summary s;
  s.add(-1);
  s.add(NAN);
  s.add(INFINITY);
  assert(!s.count && s.mean < 0);
  s.add(12);
  s.add(8);
  s.add(0);
  s.add(24);
  assert(s.lo == 0 && s.high == 24 && s.count == 4 && s.mean == 11);
  Sensors sample;
  sample.add(L"/intelcpu/0/clock/1", L"clock", L"cpu core 1", 4600.);
  sample.add(L"/intelcpu/0/clock/2", L"clock", L"cpu core 2", INFINITY);
  sample.add(L"/gpu-nvidia/0/load/1", L"load", L"gpu core", 101.);
  assert(sample.gpuLoad < 0 && sample.cpuMHz == 4600.);
  sample.add(L"/gpu-nvidia/0/load/1", L"load", L"gpu core", 0.);
  sample.add(L"/gpu-nvidia/0/temp/1", L"fan", L"fan", 1400.);
  sample.add(L"/gpu-nvidia/0/temp/2", L"fan", L"fan", 500.);
  sample.add(L"/amdcpu/0/power/1", L"power", L"cpu package", 70.);
  assert(sample.gpuLoad == 0 && sample.fanRPM == 1400. && sample.cpuW == 70.);
}
static void firmware() {
  uint8_t raw[80] = {};
  raw[4] = 72;
  for (int i = 8; i < 80; i += 36) {
    raw[i] = 17;
    raw[i + 1] = 34;
    raw[i + 12] = 1;
    raw[i + 32] = 0x80;
    raw[i + 33] = 0x0c;
  }
  MemoryModules m;
  assert(m.read(raw, sizeof(raw)) && m.count == 2 && m.slow == 3200 && m.fast == 3200 &&
         !m.incomplete);
  raw[44 + 33] = 0x10;
  m = {};
  assert(m.read(raw, sizeof(raw)) && m.slow == 3200 && m.fast == 4224);
  raw[44 + 32] = raw[44 + 33] = 0;
  m = {};
  assert(m.read(raw, sizeof(raw)) && m.incomplete);
  assert(!MemoryModules{}.read(nullptr, 0));
  for (unsigned n = 0; n < 80; ++n)
    assert(!MemoryModules{}.read(raw, n));
  raw[9] = 1;
  assert(!MemoryModules{}.read(raw, 80));
}
int main() {
  overheat();
  counters();
  firmware();
  puts("Sensor validation, thermal cutoff, activity counters and firmware tests passed.");
}
