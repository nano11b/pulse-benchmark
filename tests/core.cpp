#include "../src/core/Statistics.h"
#include <assert.h>
#include <stdio.h>
using namespace stats;
int main() {
  double x[] = {4, 2, 1, 3, 55};
  auto d = describe(x, 4);
  assert(d.median == 2.5 && d.mean == 2.5 && fabs(d.sd - sqrt(5. / 3)) < 1e-9 &&
         d.percentile(.75) == 3.25);
  assert(describe(x, 5).outliers == 1 && describe(x, 5).unstable());
  assert(!describe(x, 1).unstable() && describe(x, 5).median == 3);
  x[1] = NAN;
  assert(!describe(x, 3).count && !describe(x, 10).count && !describe(x, 0).count);
  Entry a = {}, b = {};
  a.method = 4;
  a.config = preset(1, 8);
  for (double &v : a.score)
    v = 50;
  b = a;
  assert(points(a, b) == 1000);
  a.score[7] = 25;
  assert(ratio(a, b, 7) == 2 && fabs(points(a, b, 2) - 1000 * pow(2, .25)) < 1e-8);
  a = b;
  a.score[3] = 800;
  assert(fabs(points(a, b) - 2000) < 1e-7);
  a.score[2] = 0;
  assert(!points(a, b) && !points(a, b, 0) && points(a, b, 1) > 0);
  a = b;
  a.config.threads = 16;
  assert(!mismatch(a, b));
  a.config.profile = b.config.profile = 3;
  assert(mismatch(a, b));
  a = b;
  a.method = 3;
  assert(!ratio(a, b, 0));
  a = b;
  a.config.tests[4] = false;
  assert(mismatch(a, b));
  a = b;
  a.config.queueDepth = 2;
  assert(!points(a, b));
  puts("Statistics, compatibility and scores passed");
}
