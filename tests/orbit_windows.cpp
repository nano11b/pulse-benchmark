// Defaults to no rendering. See docs/Orbit.md for opt-in graphics smoke tests.
#include <windows.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include "../Scene.h"

static SceneReport result;
static volatile LONG stop;

static DWORD WINAPI escapeWhenVisible(void *) {
  for (int i = 0; i < 300; ++i) {
    HWND view = FindWindowW(L"PulseOrbit", nullptr);
    DWORD pid = 0;
    if (view && GetWindowThreadProcessId(view, &pid) && pid == GetCurrentProcessId() &&
        IsWindowVisible(view)) {
      Sleep(500);
      if (PostMessageW(view, WM_KEYDOWN, VK_ESCAPE, 0))
        return 0;
    }
    if (InterlockedCompareExchange(&stop, 0, 0))
      return 1;
    Sleep(50);
  }
  InterlockedExchange(&stop, 1);
  return 1;
}
int main(int argc, char **argv) {
  result.width = 960;
  result.height = 540;
  result.frames = 42;
  result.fps = 123;
  if (renderScene(nullptr, &stop, result) || result.frames || result.fps || !result.status[0])
    return 1;
  stop = 1;
  if (renderScene(nullptr, &stop, result) || !wcsstr(result.status, L"Stopped"))
    return 2;
  stop = 0;
  result.quality = 5;
  if (renderScene(nullptr, &stop, result) || !wcsstr(result.status, L"Invalid"))
    return 3;
  result.quality = 0;
  if (argc == 1) {
    puts("Orbit unsupported adapter, settings and pre-cancel passed");
    return 0;
  }
  bool cancel = argc == 2 && !strcmp(argv[1], "--cancel");
  if (!cancel && (argc != 3 || strcmp(argv[1], "--render") || strlen(argv[2]) != 1 ||
                  *argv[2] < '0' || *argv[2] > '2'))
    return 4;
  if (!cancel)
    result.quality = *argv[2] - '0';
  else
    result.fullscreen = true;
  IDXGIFactory1 *factory = nullptr;
  IDXGIAdapter1 *adapter = nullptr;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
    return 5;
  HRESULT hr = factory->EnumAdapters1(0, &adapter);
  factory->Release();
  if (FAILED(hr))
    return 6;
  HANDLE worker =
      cancel ? CreateThread(nullptr, 0, escapeWhenVisible, nullptr, 0, nullptr) : nullptr;
  bool ok = (!cancel || worker) && renderScene(adapter, &stop, result);
  adapter->Release();
  wprintf(L"%ls\n", result.status);
  if (cancel) {
    if (!worker)
      return 7;
    DWORD code = 1;
    InterlockedExchange(&stop, 1);
    WaitForSingleObject(worker, INFINITE);
    GetExitCodeThread(worker, &code);
    CloseHandle(worker);
    return !code && !ok && !result.fps && wcsstr(result.status, L"Stopped") ? 0 : 8;
  }
  wprintf(L"%ls / %d frames / %.3f s / %.3f fps / CPU %.3f ms / GPU %.3f ms / %.2f MiB\n",
          result.adapter, result.frames, result.elapsed, result.fps, result.cpuMs, result.gpuMs,
          result.vramMiB);
  return ok && result.fps > 0 && result.elapsed >= 14.999999 && result.cpuMs > 0 ? 0 : 9;
}
