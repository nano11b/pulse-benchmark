#define UNICODE
#define _UNICODE
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
#include <commdlg.h>
#include "Scene.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <shlobj.h>
#include <process.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <math.h>
#include <emmintrin.h>
#include <stdarg.h>

constexpr int MiB = 1024 * 1024;
#define DROP(x)                                                                                    \
  if (x)                                                                                           \
  IUnknown_Release((IUnknown *)x)
using u32 = uint32_t;
using u64 = uint64_t;
static LARGE_INTEGER freq;
static double now() {
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return (double)t.QuadPart / freq.QuadPart;
}
static volatile LONG cancel;
static bool stopped() { return InterlockedCompareExchange(&cancel, 0, 0) != 0; }
static void fmt(wchar_t *out, int size, const wchar_t *format, ...) {
  va_list va;
  va_start(va, format);
  _vsnwprintf_s(out, size, _TRUNCATE, format, va);
  va_end(va);
}
template <int size> static void copyText(wchar_t (&out)[size], const wchar_t *s) {
  fmt(out, size, L"%ls", s);
}

#include "src/core/Statistics.h"
#include "src/hardware/Inventory.h"
static HWND win;
static constexpr UINT STEP = WM_APP + 1, RESULT = WM_APP + 2, DONE = WM_APP + 3;
static Plan plan;
struct Pages {
  BYTE *ptr;
  explicit Pages(size_t size)
      : ptr((BYTE *)VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {}
  ~Pages() {
    if (ptr)
      VirtualFree(ptr, 0, MEM_RELEASE);
  }
};
#include "Kernels.h"

#include "src/hardware/Thermal.h"
#include "src/benchmarks/Engine.h"
static bool busy, closing;
static int active = -1, completed, total, passIndex;
static double startTime;
static wchar_t message[128] = L"Ready to benchmark";
static int resolution = 1;
static int widths[] = {1280, 1920, 2560, 3840, 1600}, heights[] = {720, 1080, 1440, 2160, 900},
           quality;
static bool fullscreen;
static constexpr UINT SCENE_DONE = WM_APP + 5;
static bool rendering, hasScene;
static SceneReport scene;
static unsigned __stdcall sceneWorker(void *) {
  bool ok = renderScene(sys.adapter, &cancel, scene);
  PostMessage(win, SCENE_DONE, ok, 0);
  return 0;
}
static void startScene() {
  if (busy) {
    InterlockedExchange(&cancel, 1);
    return;
  }
  InterlockedExchange(&cancel, 0);
  busy = rendering = true;
  hasScene = false;
  memset(&scene, 0, sizeof(scene));
  scene.owner = win;
  scene.quality = quality;
  scene.fullscreen = fullscreen;
  scene.width = widths[resolution];
  scene.height = heights[resolution];
  copyText(message, L"Orbit   /   DirectX 12");
  auto worker = (HANDLE)_beginthreadex(NULL, 0, sceneWorker, NULL, 0, NULL);
  if (worker)
    CloseHandle(worker);
  else {
    busy = rendering = false;
    copyText(scene.status, L"Could not start the render thread.");
  }
}

#include "src/hardware/Stress.h"
#include "src/hardware/Monitor.h"
#include "src/storage/Library.h"
#include "src/reporting/Reports.h"
static void chooseFolder() {
  BROWSEINFOW bi = {};
  bi.hwndOwner = win;
  bi.lpszTitle = L"Select a writable folder on the drive to test";
  bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
  auto pidl = SHBrowseForFolderW(&bi);
  if (!pidl)
    return;
  wchar_t path[MAX_PATH] = {};
  bool got = SHGetPathFromIDListW(pidl, path);
  wchar_t root[] = {path[0], 58, 92, 0};
  if (got && *path && wcslen(path) < MAX_PATH - 48 && path[1] == ':' &&
      GetDriveTypeW(root) != DRIVE_REMOTE) {
    if (path[wcslen(path) - 1] != 92)
      wcscat(path, L"\\");
    copyText(sys.location, path);
    checkVolume();
  } else
    MessageBox(win, L"Choose a shorter path on a local drive.", L"Pulse", MB_ICONWARNING);
  CoTaskMemFree(pidl);
}

#include "src/app/Session.h"
#include "Cloud.h"
#include "src/app/CommandLine.h"
#include "src/ui/Canvas.h"
#include "src/ui/Dashboard.h"
#include "src/ui/Suite.h"
#include "src/ui/HealthPages.h"
#include "src/ui/OrbitPage.h"
#include "src/ui/Results.h"
#include "src/ui/Analysis.h"
#include "src/ui/Actions.h"
#include "src/ui/Window.h"

int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR, int show) {
  CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  QueryPerformanceFrequency(&freq);
  int n = 0;
  auto args = CommandLineToArgvW(GetCommandLineW(), &n);
  if (!args)
    return 1;
  bool info = n == 2 && (!wcscmp(args[1], L"--help") || !wcscmp(args[1], L"--version"));
  if (!info)
    detect();
  int rc = n > 1 ? cli(n, args) : ui::run(h, show);
  LocalFree(args);
  for (int i = 0; i < gpuCount; i++) {
    DROP(adapters[i]);
  }
  CoUninitialize();
  return rc;
}
