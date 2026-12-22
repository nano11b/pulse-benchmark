// Test the actual Windows coordinator without creating a device, benchmark
// file, or an intensive workload. Simulate missing hardware and resource errors.
#define UNICODE
#define _UNICODE
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <process.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <assert.h>
#include <emmintrin.h>
#include "../src/core/Model.h"

#define DROP(x)                                                                                    \
  if (x)                                                                                           \
  IUnknown_Release((IUnknown *)x)
using u32 = uint32_t;
using u64 = uint64_t;
constexpr int MiB = 1024 * 1024;
constexpr UINT STEP = 1, RESULT = 2, DONE = 3;
static HWND win;
static Plan plan;
struct {
  int workers = 1;
  IDXGIAdapter1 *adapter = nullptr;
  wchar_t location[MAX_PATH] = {};
} sys;
struct Pages {
  BYTE *ptr = nullptr;
  explicit Pages(size_t) {}
};
static volatile LONG batches[3], cancel;
static bool stopped() { return InterlockedCompareExchange(&cancel, 0, 0) != 0; }
static bool beforeEnd() { return false; }
static double now() { return GetTickCount64() / 1000.; }
static void halt(int) { assert(false); }
static void throttle(double) { assert(false); }
static void fmt(wchar_t *, int, const wchar_t *, ...) { assert(false); }
template <int n> static void copyText(wchar_t (&out)[n], const wchar_t *text) {
  assert(wcslen(text) < n);
  wcscpy(out, text);
}
#include "../Kernels.h"
#include "../src/benchmarks/Engine.h"

static int events, completed, results;
static bool stopOnStep;
static void inspect(UINT event, WPARAM job, LPARAM data) {
  if (event == DONE) {
    assert(!completed);
    ++completed;
    return;
  }
  assert(!completed && job < N && selected(plan, job));
  if (event == STEP) {
    assert(events == results && data == events / 4);
    ++events;
    if (stopOnStep)
      InterlockedExchange(&cancel, 1);
  } else {
    assert(event == RESULT && results + 1 == events);
    assert(*(double *)data == 0 && engineDetails.reason[job][0]);
    ++results;
  }
}

int main() {
  (void)benchmark;
  plan = preset(3, 2); // only one available worker
  plan.passes = 3;
  for (int i = 0; i < N; ++i)
    plan.tests[i] = (i == 1 || i == 3 || i == 4 || i == 10);
  runSuite(inspect);
  assert(events == 12 && completed == 1 && results == 12);

  completed = events = results = 0;
  stopOnStep = true;
  runSuite(inspect);
  assert(events == 1 && !results && completed == 1 && stopped());

  completed = events = 0;
  runSuite(inspect);
  assert(!events && !results && completed == 1);
  for (auto &reason : engineDetails.reason)
    assert(!reason[0]);

  InterlockedExchange(&cancel, 0);
  plan.threads = 1;
  stopOnStep = false;
  // Interrupt from another thread while the CPU worker is warming or running.
  plan.seconds = 5;
  HANDLE interrupter = (HANDLE)_beginthreadex(
      nullptr, 0,
      [](void *) -> unsigned {
        Sleep(40);
        InterlockedExchange(&cancel, 1);
        return 0;
      },
      nullptr, 0, nullptr);
  assert(interrupter);
  double start = now();
  assert(!workload::parallel(1, plan.seconds));
  WaitForSingleObject(interrupter, INFINITE);
  CloseHandle(interrupter);
  assert(stopped() && now() - start < 4.);
  puts("Missing device, allocation, worker, storage and cancellation paths passed");
}
