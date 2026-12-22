// Standalone host test. See docs/Orbit.md for the build command.
#include <assert.h>
#include <stdio.h>
#include "../src/graphics/FrameStats.h"
using HWND = void *;
using LONG = long;
#include "../Scene.h"

int main() {
  using namespace orbit;
  static SceneReport r{};
  assert(!summarize(r));
  r.frames = 65537;
  assert(!summarize(r));
  r.frames = 1;
  double invalids[] = {0, -1, NAN, INFINITY};
  for (double invalid : invalids) {
    r.ms[0] = invalid;
    assert(!summarize(r));
  }
  r.ms[0] = 10;
  assert(summarize(r));
  assert(r.fps == 100 && !r.low && !r.low01 && r.peak == 10 && !r.stutters);
  for (int i = 0; i < 1000; ++i)
    r.ms[i] = 10;
  r.ms[0] = 100;
  r.ms[1] = 40;
  r.frames = 99;
  assert(summarize(r) && !r.low && r.stutters == 2);
  r.frames = 100;
  assert(summarize(r) && r.low == 10 && r.slow == 40 && !r.low01);
  r.frames = 101;
  assert(summarize(r) && fabs(r.low - 1000. / 70) < 1e-9);
  r.frames = 1000;
  assert(summarize(r));
  assert(r.p50 == 10 && r.p95 == 10 && r.slow == 10 && r.p999 == 40 && r.peak == 100);
  assert(r.low01 == 10 && r.stutters == 2 && r.ms[0] == 100);
  assert(fabs(r.elapsed - 10.12) < 1e-9 && fabs(r.fps - 1000. / 10.12) < 1e-9);
  assert(fabs(r.low - 10000. / 220) < 1e-9);
  assert(validTarget(320, 240, 0) && validTarget(7680, 4320, 2));
  assert(!validTarget(319, 240, 0) && !validTarget(640, 239, 0));
  assert(!validTarget(320, 240, 3) && !validTarget(2147483647, 240, 1));
  puts("Orbit timing and bounds passed");
}
