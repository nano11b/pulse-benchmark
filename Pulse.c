#define UNICODE
#define _UNICODE
#define COBJMACROS
#include <windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <process.h>
#include <stdint.h>
#include <stdio.h>
#define MB (1024 * 1024)
#define DROP(x)                                                                \
  if (x)                                                                       \
  IUnknown_Release((IUnknown *)x)
static LARGE_INTEGER freq;
static double clockSec(void) {
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return (double)t.QuadPart / freq.QuadPart;
}
static volatile LONG cancel;
static int duration = 2;
static volatile unsigned sink;
static double cpu(void) {
  double start = clockSec(), dt;
  unsigned long long total = 0;
  do {
    for (int i = 0; i < 16384; i++) {
      double u = (i % 128) / 43. - 2, v = (i >> 7) / 64. - 1, x = 0, y = 0;
      int n = 0;
      while (n < 100 && x * x + y * y < 4) {
        double tmp = x * x - y * y + u;
        y = 2 * x * y + v;
        x = tmp;
        n++;
      }
      total += n;
    }
    sink = (unsigned)total;
    dt = clockSec() - start;
  } while (dt < duration && !cancel);
  return total / 1e6 / dt;
}
static double memory(void) {
  size_t size = 64 * MB;
  char *a =
      VirtualAlloc(NULL, size * 2, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
  if (!a)
    return 0;
  char *b = a + size;
  memset(a, 42, size);
  memset(b, 21, size);
  double start = clockSec(), dt;
  unsigned n = 0;
  void *(*volatile copy)(void *, const void *, size_t) = memcpy;
  do {
    if (n % 2)
      copy(a, b, size);
    else
      copy(b, a, size);
    n++;
    dt = clockSec() - start;
  } while (dt < duration && !cancel);
  sink = b[0];
  VirtualFree(a, 0, MEM_RELEASE);
  return size / 1e9 * n / dt;
}
static wchar_t folder[MAX_PATH];
static double disk(double *readRate) {
  wchar_t path[MAX_PATH];
  double rates[2] = {0};
  HANDLE h = INVALID_HANDLE_VALUE;
  if (!folder[0])
    return 0;
  swprintf(path, MAX_PATH, L"%lspulse-%lu-%llu.tmp", folder,
           GetCurrentProcessId(), GetTickCount64());
  unsigned *buf =
      VirtualAlloc(NULL, 4 * MB, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
  if (!buf)
    return 0;
  unsigned seed = 19;
  for (int i = 0; i < MB; i++) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    buf[i] = seed;
  }
  h = CreateFileW(path, GENERIC_WRITE | GENERIC_READ | DELETE, 0, NULL,
                  CREATE_NEW,
                  FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_NO_BUFFERING |
                      FILE_FLAG_WRITE_THROUGH,
                  NULL);
  if (h == INVALID_HANDLE_VALUE)
    goto out;
  int blocks = duration == 2 ? 32 : 128;
  for (int r = 0; r < 2; r++) {
    LARGE_INTEGER zero = {0};
    if (!SetFilePointerEx(h, zero, NULL, FILE_BEGIN))
      goto out;
    double start = clockSec();
    for (unsigned i = 0; i < blocks; i++) {
      DWORD bytes = 0;
      if (cancel)
        goto out;
      if (r) {
        buf[0] = ~i;
        if (!ReadFile(h, buf, 4 * MB, &bytes, NULL) || buf[0] != i)
          goto out;
      } else {
        buf[0] = i;
        if (!WriteFile(h, buf, 4 * MB, &bytes, NULL))
          goto out;
      }
      if (bytes != 4 * MB)
        goto out;
    }
    if (!r && !FlushFileBuffers(h))
      goto out;
    rates[r] = blocks * 4 * MB / 1e6 / (clockSec() - start);
  }
out:
  if (h != INVALID_HANDLE_VALUE)
    CloseHandle(h);
  VirtualFree(buf, 0, MEM_RELEASE);
  *readRate = rates[1];
  return rates[1] ? rates[0] : 0;
}
static double gpu(void) {
  double result = 0;
  ID3D11Device *dev = NULL;
  ID3D11DeviceContext *ctx = NULL;
  ID3D11ComputeShader *shader = NULL;
  ID3D11Buffer *buf = NULL, *stage = NULL;
  ID3D11UnorderedAccessView *view = NULL;
  ID3DBlob *code = NULL;
  HMODULE dll =
      LoadLibraryExW(L"d3dcompiler_47.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!dll)
    return 0;
  pD3DCompile compile = (pD3DCompile)GetProcAddress(dll, "D3DCompile");
  D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
  const char *src =
      "RWStructuredBuffer<float4> dst:register(u0); [numthreads(256,1,1)] void "
      "main(uint3 id:SV_DispatchThreadID){float4 "
      "x=frac(float(id.x)*float4(.013,.021,.033,.057)); [unroll] for(int "
      "i=0;i<64;i++)x=frac(x*x.wxyz+float4(.713,.509,.327,.911));dst[id.x]=x;}";
  if (!compile ||
      FAILED(compile(src, strlen(src), NULL, NULL, NULL, "main", "cs_5_0",
                     D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, NULL)))
    goto out;
  if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level,
                               1, D3D11_SDK_VERSION, &dev, NULL, &ctx)))
    goto out;
  if (FAILED(ID3D11Device_CreateComputeShader(
          dev, ID3D10Blob_GetBufferPointer(code),
          ID3D10Blob_GetBufferSize(code), NULL, &shader)))
    goto out;
  D3D11_BUFFER_DESC desc = {4 * MB,
                            D3D11_USAGE_DEFAULT,
                            D3D11_BIND_UNORDERED_ACCESS,
                            0,
                            D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,
                            16};
  if (FAILED(ID3D11Device_CreateBuffer(dev, &desc, NULL, &buf)))
    goto out;
  D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {0};
  ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
  ud.Buffer.NumElements = 262144;
  if (FAILED(ID3D11Device_CreateUnorderedAccessView(dev, (ID3D11Resource *)buf,
                                                    &ud, &view)))
    goto out;
  D3D11_BUFFER_DESC sd = {16, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0,
                          0};
  if (FAILED(ID3D11Device_CreateBuffer(dev, &sd, NULL, &stage)))
    goto out;
  ID3D11DeviceContext_CSSetShader(ctx, shader, NULL, 0);
  ID3D11DeviceContext_CSSetUnorderedAccessViews(ctx, 0, 1, &view, NULL);
  double start = 0, dt = 0;
  int n = 0;
  do {
    for (int i = 0; i < 8; i++)
      ID3D11DeviceContext_Dispatch(ctx, 1024, 1, 1);
    D3D11_BOX box = {0, 0, 0, 16, 1, 1};
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)stage, 0,
                                              0, 0, 0, (ID3D11Resource *)buf, 0,
                                              &box);
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)stage, 0,
                                       D3D11_MAP_READ, 0, &mapped)))
      goto out;
    sink = *(unsigned *)mapped.pData;
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)stage, 0);
    if (!start)
      start = clockSec();
    else {
      n++;
      dt = clockSec() - start;
    }
  } while (dt < duration && !cancel);
  if (dt > 0)
    result = n * 8. * 262144 / 1e6 / dt;
out:
  DROP(stage);
  DROP(view);
  DROP(buf);
  DROP(shader);
  DROP(ctx);
  DROP(dev);
  DROP(code);
  FreeLibrary(dll);
  return result;
}
static HWND win, buttons[7];
static int busy, closing, enabled[4] = {1, 1, 1, 1}, active = -1, finished,
                          extended, ran[4];
static const wchar_t *titles[] = {L"Processor", L"Graphics", L"Memory",
                                  L"Storage"};
static const wchar_t *details[] = {L"Single thread   /   M iterations/s",
                                   L"Direct3D 11 compute   /   M vectors/s",
                                   L"64 MiB copy   /   GB/s",
                                   L"Write / read   /   MB/s"};
static wchar_t values[4][80], status[100] = L"Ready to run", specs[256];
static int dpi = 96;
static int px(int i) { return MulDiv(i, dpi, 96); }
#define BG RGB(12, 16, 20)
#define CARD RGB(25, 31, 37)
#define FG RGB(242, 246, 250)
#define DIM RGB(166, 179, 191)
#define LIME RGB(189, 249, 106)
static void fill(HDC dc, int x, int y, int w, int h, COLORREF color) {
  RECT r = {px(x), px(y), px(x + w), px(y + h)};
  SetDCBrushColor(dc, color);
  FillRect(dc, &r, GetStockObject(DC_BRUSH));
}
static void label(HDC dc, int x, int y, int w, int height, int weight,
                  COLORREF color, const wchar_t *s) {
  HFONT f = CreateFontW(-px(height), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                        0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  HGDIOBJ old = SelectObject(dc, f);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, color);
  RECT r = {px(x), px(y), px(x + w), px(y + height + 10)};
  DrawTextW(dc, s, -1, &r, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
  SelectObject(dc, old);
  DeleteObject(f);
}
static void button(DRAWITEMSTRUCT *d) {
  int id = d->CtlID - 100;
  HDC dc = d->hDC;
  COLORREF bg = id == 4 ? LIME : id == active ? RGB(34, 54, 41) : CARD;
  if (d->itemState & ODS_SELECTED)
    bg = id == 4 ? RGB(155, 213, 84) : RGB(47, 58, 68);
  SetDCBrushColor(dc, bg);
  FillRect(dc, &d->rcItem, GetStockObject(DC_BRUSH));
  if (id < 4) {
    label(dc, 18, 12, 220, 19, 650, enabled[id] ? FG : DIM, titles[id]);
    label(dc, 278, 15, 43, 12, 700, enabled[id] ? LIME : DIM,
          enabled[id] ? L"ON" : L"OFF");
    label(dc, 18, 40, 300, 14, 400, DIM, details[id]);
    label(dc, 18, 68, 300, 25, 600, id == active ? LIME : FG,
          id == active  ? L"Running..."
          : *values[id] ? values[id]
                        : L"—");
  } else {
    const wchar_t *s = id == 4   ? (busy ? (cancel ? L"Stopping..." : L"Stop")
                                         : L"Run benchmark")
                       : id == 5 ? (extended ? L"Extended run" : L"Quick run")
                                 : L"Export report";
    label(dc, 16, 10, 150, 16, 650,
          id == 4                         ? BG
          : !IsWindowEnabled(d->hwndItem) ? DIM
                                          : FG,
          s);
  }
  if (d->itemState & ODS_FOCUS) {
    RECT r = d->rcItem;
    InflateRect(&r, -3, -3);
    DrawFocusRect(dc, &r);
  }
}
static void paint(HDC dc) {
  fill(dc, 0, 0, 720, 554, BG);
  for (int i = 0; i < 4; i++)
    fill(dc, 29 + i * 7, 29 - (i % 3) * 5, 4, 14 + (i % 3) * 10, LIME);
  label(dc, 69, 16, 100, 27, 750, FG, L"Pulse");
  label(dc, 156, 27, 260, 12, 650, DIM, L"WINDOWS    /    PC BENCHMARK");
  label(dc, 28, 67, 664, 16, 500, FG, specs);
  fill(dc, 28, 105, 664, 4, CARD);
  int count = 0;
  for (int i = 0; i < 4; i++)
    count += ran[i];
  if (count)
    fill(dc, 28, 105, 664 * finished / count, 4, LIME);
  label(dc, 28, 125, 322, 24, 650, FG, status);
  label(dc, 28, 429, 664, 14, 400, DIM,
        L"Select a card to toggle its test. Close other apps for consistent "
        L"results.");
  label(dc, 28, 456, 664, 14, 400, DIM,
        extended ? L"Extended   /   7 seconds per compute test   /   512 MiB "
                   L"temporary file"
                 : L"Quick   /   2 seconds per compute test   /   128 MiB "
                   L"temporary file");
  label(dc, 28, 480, 664, 14, 400, DIM, folder);
  label(dc, 28, 516, 664, 13, 500, LIME,
        L"LOCAL ONLY     /     Higher results indicate greater throughput.");
}
static unsigned __stdcall benchmark(void *arg) {
  for (int i = 0; i < 4 && !cancel; i++)
    if (ran[i]) {
      SendMessageW(win, WM_APP + 1, i, 0);
      double r = 0, v = i == 0   ? cpu()
                        : i == 1 ? gpu()
                        : i == 2 ? memory()
                                 : disk(&r);
      if (cancel)
        break;
      wchar_t text[80];
      if (!v)
        wcscpy(text, L"Unavailable");
      else if (i == 3)
        swprintf(text, 80, L"%.1f / %.1f", v, r);
      else
        swprintf(text, 80, L"%.2f", v);
      SendMessageW(win, WM_APP + 2, i, (LPARAM)text);
    }
  PostMessageW(win, WM_APP + 3, 0, 0);
  return 0;
}
static void save(void) {
  wchar_t file[MAX_PATH] = L"Pulse-results.txt";
  OPENFILENAMEW o = {0};
  o.lStructSize = sizeof(o);
  o.hwndOwner = win;
  o.lpstrFile = file;
  o.nMaxFile = MAX_PATH;
  o.lpstrFilter = L"Text report\0*.txt\0";
  o.lpstrDefExt = L"txt";
  o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetSaveFileNameW(&o))
    return;
  wchar_t report[2048];
  int n =
      swprintf(report, 2048,
               L"\xfeffPulse for Windows 1.0\r\n%ls\r\n%d seconds per compute "
               L"test, %d MiB temporary file\r\nStorage folder: %ls\r\n",
               specs, duration, duration == 2 ? 128 : 512, folder);
  for (int i = 0; i < 4; i++)
    if (ran[i])
      n += swprintf(report + n, 2048 - n, L"\r\n%ls (%ls): %ls", titles[i],
                    details[i], values[i]);
  HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, NULL);
  DWORD written;
  if (f == INVALID_HANDLE_VALUE ||
      !WriteFile(f, report, n * 2, &written, NULL) || written != n * 2)
    MessageBoxW(win, L"Could not save the complete report.", L"Pulse",
                MB_ICONERROR);
  if (f != INVALID_HANDLE_VALUE)
    CloseHandle(f);
}
static void refresh(void) {
  InvalidateRect(win, NULL, FALSE);
  for (int i = 0; i < 7; i++)
    InvalidateRect(buttons[i], NULL, FALSE);
  EnableWindow(buttons[6], !busy && finished > 0);
  EnableWindow(buttons[5], !busy);
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
  switch (m) {
  case WM_CREATE:
    win = w;
    for (int i = 0; i < 7; i++) {
      int x = i < 4 ? 28 + 338 * (i % 2) : i == 4 ? 512 : i == 5 ? 356 : 536;
      int y = i < 4 ? 174 + 124 * (i / 2) : i == 6 ? 15 : 117;
      buttons[i] = CreateWindowW(
          L"BUTTON",
          i < 4    ? titles[i]
          : i == 4 ? L"Run or stop"
          : i == 5 ? L"Toggle duration"
                   : L"Export report",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, px(x), px(y),
          px(i < 4    ? 326
             : i == 4 ? 180
             : i == 5 ? 144
                      : 156),
          px(i < 4 ? 112 : 42), w, (HMENU)(INT_PTR)(100 + i),
          GetModuleHandle(NULL), NULL);
    }
    refresh();
    return 0;
  case WM_DRAWITEM:
    button((DRAWITEMSTRUCT *)b);
    return TRUE;
  case WM_PAINT: {
    PAINTSTRUCT p;
    HDC dc = BeginPaint(w, &p);
    paint(dc);
    EndPaint(w, &p);
    return 0;
  }
  case WM_COMMAND: {
    int i = LOWORD(a) - 100;
    if (i < 0 || i > 6)
      return 0;
    if (busy) {
      if (i == 4)
        InterlockedExchange(&cancel, 1);
      refresh();
      return 0;
    }
    if (i == 6) {
      save();
      return 0;
    }
    if (i < 4)
      enabled[i] = !enabled[i];
    if (i == 5)
      extended = !extended;
    if (i == 4) {
      if (!(enabled[0] || enabled[1] || enabled[2] || enabled[3])) {
        wcscpy(status, L"Select a test");
        refresh();
        return 0;
      }
      cancel = 0;
      busy = 1;
      finished = 0;
      duration = extended ? 7 : 2;
      memcpy(ran, enabled, sizeof(ran));
      for (i = 0; i < 4; i++)
        wcscpy(values[i], ran[i] ? L"Pending" : L"Skipped");
      uintptr_t thread = _beginthreadex(NULL, 0, benchmark, NULL, 0, NULL);
      if (thread)
        CloseHandle((HANDLE)thread);
      else {
        busy = 0;
        wcscpy(status, L"Could not start");
      }
    }
    refresh();
    return 0;
  }
  case WM_APP + 1:
    active = (int)a;
    swprintf(status, 100, L"Testing %ls", titles[a]);
    refresh();
    return 0;
  case WM_APP + 2:
    wcscpy(values[a], (wchar_t *)b);
    finished++;
    active = -1;
    refresh();
    return 0;
  case WM_APP + 3: {
    busy = 0;
    active = -1;
    int failed = 0;
    for (int i = 0; i < 4; i++) {
      if (!wcscmp(values[i], L"Pending"))
        wcscpy(values[i], L"Stopped");
      if (!wcscmp(values[i], L"Unavailable"))
        failed++;
    }
    wcscpy(status, cancel   ? L"Run stopped"
                   : failed ? L"Some tests unavailable"
                            : L"Run complete");
    if (closing)
      DestroyWindow(w);
    else
      refresh();
    return 0;
  }
  case WM_CLOSE:
    if (busy) {
      closing = 1;
      InterlockedExchange(&cancel, 1);
      refresh();
      return 0;
    }
    break;
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(w, m, a, b);
}
int WINAPI wWinMain(HINSTANCE h, HINSTANCE prev, PWSTR cmd, int show) {
  SetProcessDPIAware();
  QueryPerformanceFrequency(&freq);
  HDC screen = GetDC(NULL);
  dpi = GetDeviceCaps(screen, LOGPIXELSX);
  ReleaseDC(NULL, screen);
  DWORD len = GetTempPathW(MAX_PATH, folder);
  if (!len || len > MAX_PATH - 55)
    folder[0] = 0;
  wchar_t cpuName[130] = L"Windows PC";
  DWORD size = sizeof(cpuName);
  RegGetValueW(HKEY_LOCAL_MACHINE,
               L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
               L"ProcessorNameString", RRF_RT_REG_SZ, NULL, cpuName, &size);
  MEMORYSTATUSEX ram = {.dwLength = sizeof(ram)};
  GlobalMemoryStatusEx(&ram);
  swprintf(specs, 256, L"%ls   /   %lu threads   /   %.1f GiB RAM", cpuName,
           GetActiveProcessorCount(ALL_PROCESSOR_GROUPS),
           ram.ullTotalPhys / (1024. * MB));
  WNDCLASSW wc = {0};
  wc.hInstance = h;
  wc.lpszClassName = L"PulseBench";
  wc.lpfnWndProc = proc;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
  if (!RegisterClassW(&wc))
    return 1;
  RECT r = {0, 0, px(720), px(554)};
  DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
  AdjustWindowRect(&r, style, FALSE);
  HWND w = CreateWindowW(wc.lpszClassName, L"Pulse  /  PC Benchmark", style,
                         CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                         r.bottom - r.top, NULL, NULL, h, NULL);
  if (!w)
    return 1;
  ShowWindow(w, show);
  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0)
    if (!IsDialogMessageW(w, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  return 0;
}
