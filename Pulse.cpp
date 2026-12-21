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

constexpr int MiB = 1024 * 1024, N = 12;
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
struct Machine {
  wchar_t processor[160], motherboard[160], bios[120], capacity[120], cores[120], gpu[160],
      location[MAX_PATH], volume[160];
  int workers;
  IDXGIAdapter1 *adapter;
} sys;

static void registry(const wchar_t *key, const wchar_t *name, wchar_t *dst, DWORD bytes) {
  if (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, NULL, dst, &bytes) !=
          ERROR_SUCCESS ||
      !*dst)
    wcscpy(dst, L"Unknown");
}
static void checkVolume() {
  wchar_t root[MAX_PATH] = {}, fs[40] = {};
  ULARGE_INTEGER freeBytes = {}, total = {};
  if (GetVolumePathNameW(sys.location, root, MAX_PATH) &&
      GetDiskFreeSpaceExW(sys.location, &freeBytes, &total, NULL)) {
    GetVolumeInformationW(root, NULL, 0, NULL, NULL, NULL, fs, 40);
    fmt(sys.volume, 160, L"%ls   %ls    /    %.1f GiB free of %.1f GiB", root, fs,
        freeBytes.QuadPart / (1024. * MiB), total.QuadPart / (1024. * MiB));
  } else
    copyText(sys.volume, L"Choose a writable folder");
}
static IDXGIAdapter1 *adapters[32];
static int gpuCount, gpuIndex;
static void chooseGpu(int index) {
  DXGI_ADAPTER_DESC1 desc = {};
  if (index < 0 || index >= gpuCount || FAILED(IDXGIAdapter1_GetDesc1(adapters[index], &desc)))
    return;
  gpuIndex = index;
  sys.adapter = adapters[index];
  fmt(sys.gpu, 160, L"%ls   /   %.1f GiB dedicated", desc.Description,
      desc.DedicatedVideoMemory / (1024. * MiB));
  if (gpuCount > 1) {
    wchar_t name[160];
    fmt(name, 160, L"GPU %d   /   %ls", index + 1, sys.gpu);
    copyText(sys.gpu, name);
  }
}
static void detect() {
  registry(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString",
           sys.processor, sizeof(sys.processor));
  const wchar_t *key = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
  registry(key, L"BaseBoardProduct", sys.motherboard, sizeof(sys.motherboard));
  registry(key, L"BIOSVersion", sys.bios, sizeof(sys.bios));
  DWORD threads = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS), size = 0;
  sys.workers = threads > 64 ? 64 : threads ? threads : 1;
  GetLogicalProcessorInformationEx(RelationProcessorCore, NULL, &size);
  BYTE *info = (BYTE *)malloc(size);
  int cores = 0;
  if (info && GetLogicalProcessorInformationEx(
                  RelationProcessorCore, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)info, &size)) {
    for (DWORD off = 0; off < size;) {
      auto *p = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(info + off);
      if (!p->Size)
        break;
      cores++;
      off += p->Size;
    }
  }
  free(info);
  if (cores)
    fmt(sys.cores, 120, L"%d cores    /    %lu logical processors    /    %d workers", cores,
        threads, sys.workers);
  else
    fmt(sys.cores, 120, L"%lu logical processors    /    %d workers", threads, sys.workers);
  MEMORYSTATUSEX mem = {};
  mem.dwLength = sizeof(mem);
  GlobalMemoryStatusEx(&mem);
  fmt(sys.capacity, 120, L"%.1f GiB usable physical memory", mem.ullTotalPhys / (1024. * MiB));
  copyText(sys.gpu, L"No hardware adapter detected");
  IDXGIFactory1 *factory = nullptr;
  if (SUCCEEDED(CreateDXGIFactory1(IID_IDXGIFactory1, (void **)&factory))) {
    for (UINT i = 0;; i++) {
      IDXGIAdapter1 *a = nullptr;
      if (FAILED(IDXGIFactory1_EnumAdapters1(factory, i, &a)))
        break;
      DXGI_ADAPTER_DESC1 desc = {};
      if (SUCCEEDED(IDXGIAdapter1_GetDesc1(a, &desc)) &&
          !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
        adapters[gpuCount++] = a;
        if (gpuCount == 32)
          break;
        continue;
      }
      DROP(a);
    }
    DROP(factory);
    chooseGpu(0);
  }
  DWORD n = GetTempPathW(MAX_PATH, sys.location);
  if (!n || n > MAX_PATH - 48)
    sys.location[0] = 0;
  checkVolume();
}

static HWND win;
static constexpr UINT STEP = WM_APP + 1, RESULT = WM_APP + 2, DONE = WM_APP + 3;
static const wchar_t *groups[] = {L"Processor", L"Graphics", L"Memory", L"Storage"};
static const int beginAt[] = {0, 3, 4, 8, 12};
static const wchar_t *jobs[] = {
    L"Single thread", L"Multi-thread", L"Integer mix", L"Shader compute",  L"Read",
    L"Write",         L"Copy",         L"Latency",     L"Sequential read", L"Sequential write",
    L"4 KiB read",    L"4 KiB write"};
static const wchar_t *units[] = {L"M iter/s", L"M iter/s", L"M ops/s", L"M vectors/s",
                                 L"GB/s",     L"GB/s",     L"GB/s",    L"ns",
                                 L"MB/s",     L"MB/s",     L"IOPS",    L"IOPS"};
static int groupOf(int i) { return i < 3 ? 0 : i < 4 ? 1 : i < 8 ? 2 : 3; }
struct Plan {
  bool enabled[4];
  int passes, blocks;
  double seconds;
};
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
struct Worker {
  HANDLE start;
  double *deadline;
  bool integer;
  u64 count;
  double finish;
  unsigned checksum;
};
static unsigned __stdcall runThread(void *param) {
  Worker &w = *(Worker *)param;
  WaitForSingleObject(w.start, INFINITE);
  unsigned input = 2148437;
  do {
    w.count += cpuBatch(w.integer, input);
    w.finish = now();
  } while (w.finish < *w.deadline && !stopped());
  w.checksum = input;
  return 0;
}
static double cpu(int task, double duration) {
  Worker workers[64] = {};
  HANDLE handles[64] = {};
  int n = task == 0 ? 1 : sys.workers;
  HANDLE gate = CreateEventW(NULL, TRUE, FALSE, NULL);
  if (!gate)
    return 0;
  int created = 0;
  double deadline = 0;
  for (int j = 0; j < n; j++) {
    workers[j] = {gate, &deadline, task == 2, 0, 0, 0};
    handles[j] = (HANDLE)_beginthreadex(NULL, 0, runThread, workers + j, 0, NULL);
    if (!handles[j])
      break;
    created++;
  }
  double start = now(), finish = start;
  deadline = start + duration;
  SetEvent(gate);
  u64 total = 0;
  for (int i = 0; i < created; i++) {
    WaitForSingleObject(handles[i], INFINITE);
    CloseHandle(handles[i]);
    total += workers[i].count;
    sink = workers[i].checksum;
    if (workers[i].finish > finish)
      finish = workers[i].finish;
  }
  CloseHandle(gate);
  return n == created && finish > start ? total / 1e6 / (finish - start) : 0;
}
extern "C" void readTemperatures(int *, int *);
static constexpr UINT TEMPS = WM_APP + 6, STRESS_DONE = WM_APP + 7;
static constexpr int durations[] = {15, 60, 300, 900};
static const wchar_t *modes[] = {L"CPU", L"Memory", L"GPU", L"Combined"};
struct LoadPoint {
  double elapsed;
  long count[3];
  int cpu, gpu;
};
struct LoadReport {
  int mode, seconds, limit, n, peakCPU, peakGPU;
  double began;
  LoadPoint rows[920];
  wchar_t state[124];
} load;
static bool testing, polling, armed;
static int mode, durationIndex, threshold = 85, cpuTemp, gpuTemp, seen;
static double lastReading;
static volatile LONG batches[3], failure;
static volatile LONG seeds[] = {123456789, 78434113, 19088743, 4444499};
static unsigned __stdcall probe(void *) {
  int c = 0, g = 0;
  readTemperatures(&c, &g);
  PostMessage(win, TEMPS, c, g);
  return 0;
}
static void poll() {
  if (polling)
    return;
  HANDLE h = (HANDLE)_beginthreadex(nullptr, 0, probe, nullptr, 0, nullptr);
  if (h) {
    polling = true;
    CloseHandle(h);
  }
}
static bool wants(int m, int i) { return m == i || m == 3; }
static int needed(int m) { return m == 3 ? 3 : m == 2 ? 2 : 1; }
static int sensors() { return (cpuTemp ? 1 : 0) | (gpuTemp ? 2 : 0); }
static void halt(int reason) {
  InterlockedCompareExchange(&failure, reason, 0);
  InterlockedExchange(&cancel, 1);
}
static void checkHeat() {
  if (!testing)
    return;
  int mask = needed(load.mode);
  if ((mask & 1 && cpuTemp >= load.limit) || (mask & 2 && gpuTemp >= load.limit))
    halt(4);
  if (seen & ~sensors())
    halt(5);
  seen |= mask & sensors();
}
static void loadSample() {
  double elapsed = now() - load.began;
  if (load.n > 1 && elapsed - load.rows[load.n - 1].elapsed < .3)
    load.n--;
  if (load.n >= 920)
    return;
  auto &pt = load.rows[load.n++];
  pt.elapsed = elapsed;
  for (int i = 0; i < 3; i++)
    pt.count[i] = InterlockedCompareExchange(batches + i, 0, 0);
  pt.cpu = cpuTemp;
  pt.gpu = gpuTemp;
  if (cpuTemp > load.peakCPU)
    load.peakCPU = cpuTemp;
  if (gpuTemp > load.peakGPU)
    load.peakGPU = gpuTemp;
}
static bool beforeEnd() { return !stopped() && now() - load.began < load.seconds; }
static unsigned __stdcall burnCpu(void *) {
  constexpr u32 answers[] = {1541073153u, 893471810u, 163887794u, 2781301672u};
  while (beforeEnd()) {
    u32 a = seeds[0], b = seeds[1], c = seeds[2], d = seeds[3];
    for (int i = 0; i < 131072; i++) {
      random32(a);
      random32(b);
      random32(c);
      random32(d);
    }
    if (a != answers[0] || b != answers[1] || c != answers[2] || d != answers[3]) {
      halt(1);
      break;
    }
    InterlockedIncrement(batches);
  }
  return 0;
}
static unsigned __stdcall burnRam(void *) {
  Pages memory(128 * MiB);
  if (!memory.ptr) {
    halt(6);
    return 0;
  }
  auto p = (volatile u32 *)memory.ptr;
  u32 salt = 0x55555555;
  while (beforeEnd()) {
    for (u32 i = 0; i < 32 * MiB; i++)
      p[i] = (i * 2654435761u) ^ salt;
    for (u32 i = 0; i < 32 * MiB; i++)
      if (p[i] != ((i * 2654435761u) ^ salt)) {
        halt(2);
        return 0;
      }
    random32(salt);
    InterlockedIncrement(batches + 1);
  }
  return 0;
}
static bool verifyGpu(const void *data, u32 first) {
  auto p = (const u32 *)data;
  for (u32 j = 0; j < 4; j++) {
    u32 x = first + j + 1;
    for (int k = 0; k < 128; k++)
      random32(x);
    if (p[j] != x)
      return false;
  }
  return true;
}

static double gpu(double duration, bool verify = false) {
  if (!sys.adapter)
    return 0;
  double result = 0;
  ID3D11Device *dev = NULL;
  ID3D11DeviceContext *ctx = NULL;
  ID3D11ComputeShader *shader = NULL;
  ID3D11Buffer *buf = NULL, *stage = NULL;
  ID3D11UnorderedAccessView *view = NULL;
  ID3DBlob *code = NULL;
  HMODULE dll = LoadLibraryExW(L"d3dcompiler_47.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!dll)
    return 0;
  pD3DCompile compile = (pD3DCompile)GetProcAddress(dll, "D3DCompile");
  auto execute = [&]() {
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    const char *src = "RWStructuredBuffer<float4> dst:register(u0); [numthreads(256,1,1)] void "
                      "main(uint3 id:SV_DispatchThreadID){float4 "
                      "x=frac(float(id.x)*float4(.013,.021,.033,.057)); [unroll] for(int "
                      "i=0;i<64;i++)x=frac(x*x.wxyz+float4(.713,.509,.327,.911));dst[id.x]=x;}";
    if (verify)
      src = "RWStructuredBuffer<uint4> dst:register(u0); [numthreads(256,1,1)] void main(uint3 "
            "id:SV_DispatchThreadID){uint4 x=id.x*4u+uint4(1,2,3,4); [loop] for(uint "
            "i=0;i<128;i++){x^=x<<13;x^=x>>17;x^=x<<5;}dst[id.x]=x;}";
    if (!compile || FAILED(compile(src, strlen(src), NULL, NULL, NULL, "main", "cs_5_0",
                                   D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, NULL)))
      return;
    if (FAILED(D3D11CreateDevice((IDXGIAdapter *)sys.adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL, 0,
                                 &level, 1, D3D11_SDK_VERSION, &dev, NULL, &ctx)))
      return;
    if (FAILED(ID3D11Device_CreateComputeShader(dev, code->lpVtbl->GetBufferPointer(code),
                                                code->lpVtbl->GetBufferSize(code), NULL, &shader)))
      return;
    D3D11_BUFFER_DESC desc = {4 * MiB,
                              D3D11_USAGE_DEFAULT,
                              D3D11_BIND_UNORDERED_ACCESS,
                              0,
                              D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,
                              16};
    if (FAILED(ID3D11Device_CreateBuffer(dev, &desc, NULL, &buf)))
      return;
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
    ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    ud.Buffer.NumElements = 262144;
    if (FAILED(ID3D11Device_CreateUnorderedAccessView(dev, (ID3D11Resource *)buf, &ud, &view)))
      return;
    D3D11_BUFFER_DESC sd = {16, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0};
    if (FAILED(ID3D11Device_CreateBuffer(dev, &sd, NULL, &stage)))
      return;
    ID3D11DeviceContext_CSSetShader(ctx, shader, NULL, 0);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(ctx, 0, 1, &view, NULL);
    double start = 0, dt = 0;
    int n = 0;
    do {
      for (int i = 0; i < (verify ? 1 : 8); i++)
        ID3D11DeviceContext_Dispatch(ctx, 1024, 1, 1);
      UINT base = verify ? ((u32)n * 1031u % 262144u) * 16 : 0;
      D3D11_BOX box = {base, 0, 0, base + 16, 1, 1};
      ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)stage, 0, 0, 0, 0,
                                                (ID3D11Resource *)buf, 0, &box);
      D3D11_MAPPED_SUBRESOURCE mapped;
      if (FAILED(
              ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)stage, 0, D3D11_MAP_READ, 0, &mapped)))
        return;
      bool correct = !verify || verifyGpu(mapped.pData, base / 4);
      sink = *(unsigned *)mapped.pData;
      ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)stage, 0);
      if (verify) {
        if (!correct) {
          halt(3);
          return;
        }
        InterlockedIncrement(batches + 2);
      }
      if (!start)
        start = now();
      else {
        n++;
        dt = now() - start;
      }
    } while (verify ? beforeEnd() : (dt < duration && !stopped()));
    if (dt > 0)
      result = n * 8. * 262144 / 1e6 / dt;
  };
  execute();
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
// Each file is created exclusively and removed by Windows when its handle closes.
struct TempFile {
  HANDLE file = INVALID_HANDLE_VALUE;
  Pages pages{4 * MiB};
  u32 seed = 19;
  bool open() {
    if (!sys.location[0] || !pages.ptr)
      return false;
    ULARGE_INTEGER freeBytes = {};
    if (!GetDiskFreeSpaceExW(sys.location, &freeBytes, NULL, NULL) ||
        freeBytes.QuadPart < (plan.blocks * 4 + 32) * MiB)
      return false;
    wchar_t path[MAX_PATH];
    fmt(path, MAX_PATH, L"%lspulse-%lu-%llu.tmp", sys.location, GetCurrentProcessId(),
        GetTickCount64());
    u32 *data = (u32 *)pages.ptr;
    for (int i = 0; i < MiB; i++)
      data[i] = random32(seed);
    file = CreateFileW(path, GENERIC_WRITE | GENERIC_READ | DELETE, 0, NULL, CREATE_NEW,
                       FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH,
                       NULL);
    return file != INVALID_HANDLE_VALUE;
  }
  ~TempFile() {
    if (file != INVALID_HANDLE_VALUE)
      CloseHandle(file);
  }
  double test(int task) {
    if (file == INVALID_HANDLE_VALUE)
      return 0;
    bool random = task >= 10, read = task % 2 == 0;
    int count = random ? plan.blocks * 4 : plan.blocks;
    DWORD size = random ? 4096 : 4 * MiB;
    LARGE_INTEGER pos = {};
    if (!SetFilePointerEx(file, pos, NULL, FILE_BEGIN))
      return 0;
    double begin = now();
    for (int j = 0; j < count; j++) {
      if (stopped())
        return 0;
      if (random) {
        pos.QuadPart = (random32(seed) % (plan.blocks * 1024)) * 4096LL;
        if (!SetFilePointerEx(file, pos, NULL, FILE_BEGIN))
          return 0;
      }
      DWORD n = 0;
      auto *data = (u32 *)pages.ptr;
      if (read) {
        data[0] = ~(u32)j;
        if (!ReadFile(file, data, size, &n, NULL) || (!random && data[0] != (u32)j))
          return 0;
      } else {
        data[0] = j;
        if (!WriteFile(file, data, size, &n, NULL))
          return 0;
      }
      if (n != size)
        return 0;
    }
    if (!read && !FlushFileBuffers(file))
      return 0;
    double dt = now() - begin;
    return dt > 0 ? (random ? count : count * size / 1e6) / dt : 0;
  }
};
static unsigned __stdcall benchmark(void *) {
  for (int pass = 0; pass < plan.passes && !stopped(); pass++) {
    TempFile disk;
    bool writable = false;
    int order[] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 8, 10, 11};
    for (int i : order) {
      if (stopped())
        break;
      if (!plan.enabled[groupOf(i)])
        continue;
      SendMessage(win, STEP, i, pass);
      double v = 0;
      if (i < 3) {
        cpu(i, .12);
        if (!stopped())
          v = cpu(i, plan.seconds);
      } else if (i == 3)
        v = gpu(plan.seconds);
      else if (i < 8)
        v = memory(i, plan.seconds);
      else {
        if (i == 9) {
          writable = disk.open();
          if (writable) {
            v = disk.test(i);
            writable = v > 0;
          }
        } else if (writable)
          v = disk.test(i);
      }
      if (!stopped())
        SendMessage(win, RESULT, i, (LPARAM)&v);
    }
  }
  PostMessage(win, DONE, 0, 0);
  return 0;
}
struct Record {
  double sample[N][3];
  int count[N];
  Plan config;
  wchar_t date[60], location[MAX_PATH], device[160];
  bool interrupted;
  double loss[N];
  double spread(int job) const {
    const auto &v = sample[job];
    const double middle = score(job);
    if (count[job] != 3 || middle <= 0)
      return -1;
    return 100 * (fmax(v[0], fmax(v[1], v[2])) - fmin(v[0], fmin(v[1], v[2]))) / middle;
  }
  double score(int job) const {
    int n = count[job];
    if (!n || sample[job][0] <= 0)
      return 0;
    double x = sample[job][0], y = sample[job][1], z = sample[job][2];
    if (n == 1)
      return x;
    if (y <= 0)
      return 0;
    if (n == 2)
      return (x + y) * .5;
    if (z <= 0)
      return 0;
    return x > y ? (z > x ? x : z < y ? y : z) : (z > y ? y : z < x ? x : z);
  }
};
static Record record;
static bool busy, closing, extended, enabled[4] = {true, true, true, true};
static int tab, active = -1, completed, total, passIndex;
static double startTime;
static wchar_t message[128] = L"Ready to benchmark";
static void resultText(const Record &r, int i, wchar_t *buf, bool unit) {
  double v = r.score(i);
  const wchar_t *fallback = r.count[i]                                      ? L"Unavailable"
                            : r.interrupted && r.config.enabled[groupOf(i)] ? L"Stopped"
                                                                            : L"—";
  if (!v)
    fmt(buf, 64, L"%ls", fallback);
  else
    fmt(buf, 64, v >= 1000 ? L"%.0f%ls%ls" : L"%.2f%ls%ls", v, unit ? L"  " : L"",
        unit ? units[i] : L"");
}
static bool csv(const wchar_t *path, const Record &r) {
  FILE *f = _wfopen(path, L"wb");
  if (!f)
    return false;
  fputs(
      "\xEF\xBB\xBF"
      "Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume\r\n",
      f);
  auto field = [&](const wchar_t *s) {
    char buf[1024] = {};
    WideCharToMultiByte(CP_UTF8, 0, s, -1, buf, sizeof(buf), NULL, NULL);
    fputc('"', f);
    if (strchr("=+-@", buf[0]) && buf[0])
      fputc(39, f);
    for (char *p = buf; *p; p++) {
      if (*p == '"')
        fputc('"', f);
      fputc(*p, f);
    }
    fputc('"', f);
  };
  for (int i = 0; i < N; i++)
    if (r.config.enabled[groupOf(i)]) {
      const wchar_t *fields[] = {r.date, groups[groupOf(i)], jobs[i], units[i]};
      for (auto s : fields) {
        field(s);
        fputc(',', f);
      }
      if (r.score(i))
        fprintf(f, "%.5f", r.score(i));
      for (double x : r.sample[i]) {
        fputc(',', f);
        if (x > 0)
          fprintf(f, "%.5f", x);
      }
      fprintf(f, ",%s,%d,%s,",
              r.count[i] < r.config.passes ? "Stopped"
              : r.score(i)                 ? "OK"
                                           : "Unavailable",
              sys.workers, r.config.passes == 1 ? "Quick" : "Extended");
      field(sys.processor);
      fputc(',', f);
      field(r.device);
      fputc(',', f);
      wchar_t volume[4] = {};
      if (r.location[1] == L':')
        wcsncpy(volume, r.location, 2);
      field(volume);
      fputs("\r\n", f);
    }
  bool ok = !ferror(f);
  return fclose(f) == 0 && ok;
}
static int resolution = 0;
static constexpr int widths[] = {1920, 2560, 3840}, heights[] = {1080, 1440, 2160};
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
static bool exportFrames(const wchar_t *path) {
  FILE *f = _wfopen(path, L"wb");
  if (!f)
    return false;
  fprintf(f, "Frame,Frame_ms,Width,Height,Mean_FPS,Low_1_percent_FPS,P99_ms\r\n");
  for (int i = 0; i < scene.frames; i++)
    fprintf(f, "%d,%.5f,%d,%d,%.3f,%.3f,%.4f\r\n", i + 1, scene.ms[i], scene.width, scene.height,
            scene.fps, scene.low, scene.slow);
  bool good = !ferror(f);
  return !fclose(f) && good;
}

static unsigned __stdcall burnGpu(void *) {
  double result = gpu(load.seconds, true);
  if (!stopped() && (!result || !InterlockedCompareExchange(batches + 2, 0, 0)))
    halt(7);
  return 0;
}
static unsigned __stdcall loadWorker(void *) {
  HANDLE handles[66];
  int n = 0;
  auto launch = [&](unsigned(__stdcall *fn)(void *)) {
    HANDLE h = (HANDLE)_beginthreadex(nullptr, 0, fn, nullptr, 0, nullptr);
    if (!h)
      halt(6);
    else
      handles[n++] = h;
  };
  if (wants(load.mode, 2))
    launch(burnGpu);
  if (wants(load.mode, 1))
    launch(burnRam);
  if (wants(load.mode, 0))
    for (int j = 0; j < sys.workers && !stopped(); j++)
      launch(burnCpu);
  for (int j = 0; j < n; j++) {
    WaitForSingleObject(handles[j], INFINITE);
    CloseHandle(handles[j]);
  }
  PostMessage(win, STRESS_DONE, 0, 0);
  return 0;
}
static void startLoad() {
  if (testing) {
    InterlockedExchange(&cancel, 1);
    return;
  }
  if (busy)
    return;
  if (now() - lastReading > 4)
    cpuTemp = gpuTemp = 0;
  int required = needed(mode);
  if ((required & 1 && cpuTemp >= threshold) || (required & 2 && gpuTemp >= threshold)) {
    armed = false;
    copyText(load.state, L"Temperature already at limit. Let the system cool.");
    return;
  }
  if ((sensors() & required) != required && !armed) {
    armed = true;
    return;
  }
  armed = false;
  busy = testing = true;
  load = {};
  load.mode = mode;
  load.seconds = durations[durationIndex];
  load.limit = threshold;
  seen = sensors() & required;
  failure = 0;
  for (auto &x : batches)
    x = 0;
  InterlockedExchange(&cancel, 0);
  load.began = now();
  loadSample();
  copyText(message, L"Stress test running");
  copyText(load.state, L"Verifying results under load");
  HANDLE h = (HANDLE)_beginthreadex(nullptr, 0, loadWorker, nullptr, 0, nullptr);
  if (h)
    CloseHandle(h);
  else {
    halt(6);
    PostMessage(win, STRESS_DONE, 0, 0);
  }
}
static void finishLoad() {
  loadSample();
  busy = testing = false;
  const wchar_t *causes[] = {L"",
                             L"CPU calculation mismatch",
                             L"Memory pattern mismatch",
                             L"GPU output mismatch",
                             L"Temperature limit reached",
                             L"Temperature reading lost",
                             L"Insufficient resources",
                             L"Direct3D test unavailable or interrupted"};
  int reason = failure;
  bool incomplete = false;
  for (int j = 0; j < 3; j++)
    if (wants(load.mode, j) && !load.rows[load.n - 1].count[j])
      incomplete = true;
  copyText(load.state, reason       ? causes[reason]
                       : stopped()  ? L"Stopped by user"
                       : incomplete ? L"Incomplete test"
                                    : L"Completed without a detected mismatch");
  copyText(message, L"Stress test ended");
}
static bool exportLoad(const wchar_t *path) {
  FILE *f = _wfopen(path, L"wb");
  if (!f)
    return false;
  fprintf(f, "Mode,Target_seconds,Limit_C,Elapsed_s,CPU_batches,RAM_passes,GPU_batches,CPU_C,GPU_C,"
             "Result\r\n");
  for (int i = 0; i < load.n; i++) {
    auto &p = load.rows[i];
    fprintf(f, "%ls,%d,%d,%.3f,%ld,%ld,%ld,", modes[load.mode], load.seconds, load.limit, p.elapsed,
            p.count[0], p.count[1], p.count[2]);
    if (p.cpu)
      fprintf(f, "%d", p.cpu);
    fputc(',', f);
    if (p.gpu)
      fprintf(f, "%d", p.gpu);
    fprintf(f, ",%ls\r\n", load.state);
  }
  bool ok = !ferror(f);
  return !fclose(f) && ok;
}

static bool writeScore(const wchar_t *);
static bool canScore();
static void exportReport() {
  wchar_t path[MAX_PATH] = L"Pulse-results.csv";
  if (tab == 7)
    copyText(path, L"Pulse-Scores.csv");
  if (tab == 6)
    copyText(path, L"Pulse-Stress.csv");
  if (tab == 5)
    copyText(path, L"Pulse-Orbit.csv");
  OPENFILENAMEW o = {};
  o.lStructSize = sizeof(o);
  o.hwndOwner = win;
  o.lpstrFile = path;
  o.nMaxFile = MAX_PATH;
  o.lpstrFilter = L"CSV report\0*.csv\0";
  o.lpstrDefExt = L"csv";
  o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (GetSaveFileNameW(&o) && !(tab == 7   ? writeScore(path)
                                : tab == 6 ? exportLoad(path)
                                : tab == 5 ? exportFrames(path)
                                           : csv(path, record)))
    MessageBox(win, L"Unable to write report.", L"Pulse", MB_ICONERROR);
}
// Launch the companion by absolute path. Never route user paths through a shell.
static void companion(int id) {
  const bool pdf = id == 61;
  if (id == 63) {
    wchar_t endpoint[512] = {}, prompt[920];
    DWORD size = GetEnvironmentVariableW(L"PULSE_URL", endpoint, 512);
    if (!size || size >= 512 || !GetEnvironmentVariableW(L"PULSE_RESULTS_TOKEN", NULL, 0)) {
      MessageBox(
          win,
          L"Set PULSE_URL and your private PULSE_RESULTS_TOKEN as described in cloud/README.md.",
          L"Pulse   /   Offline", MB_ICONINFORMATION);
      return;
    }
    fmt(prompt, 920,
        L"Sync up to 20 saved runs with %ls?\n\nThis sends local timestamps, profiles, version, "
        L"platform and medians. No hardware names or paths are included. A private summary file "
        L"will be saved beside local history. Nothing is posted to the leaderboard.",
        endpoint);
    if (MessageBox(win, prompt, L"Pulse   /   Sync private history",
                   MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
      return;
  }
  wchar_t exe[MAX_PATH] = {}, output[MAX_PATH] = L"Pulse-results.pdf", temp[MAX_PATH] = {},
          dir[MAX_PATH] = {};
  DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
  if (!n || n >= MAX_PATH || !wcsrchr(exe, L'\\'))
    return;
  wcsrchr(exe, L'\\')[1] = 0;
  if (wcslen(exe) > MAX_PATH - 17)
    return;
  wcscat(exe, L"pulse-cloud.exe");
  if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
    MessageBox(win, L"Keep pulse-cloud.exe beside Pulse to use reports, SMART and sync.", L"Pulse",
               MB_ICONINFORMATION);
    return;
  }
  wchar_t args[MAX_PATH * 4];
  if (pdf) {
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof(o);
    o.hwndOwner = win;
    o.lpstrFile = output;
    o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"PDF report\0*.pdf\0";
    o.lpstrDefExt = L"pdf";
    o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&o))
      return;
    DWORD len = GetTempPathW(MAX_PATH, dir);
    if (!len || len > MAX_PATH - 16 || !GetTempFileNameW(dir, L"pls", 0, temp) ||
        !csv(temp, record)) {
      if (*temp)
        DeleteFileW(temp);
      MessageBox(win, L"Unable to prepare the report.", L"Pulse", MB_ICONERROR);
      return;
    }
    fmt(args, MAX_PATH * 4, L"\"%ls\" pdf \"%ls\" \"%ls\"", exe, temp, output);
  } else
    fmt(args, MAX_PATH * 4, L"\"%ls\" %ls", exe, id == 63 ? L"sync-window" : L"health-window");
  STARTUPINFOW si = {};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi = {};
  bool ok = CreateProcessW(exe, args, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
  if (ok) {
    if (pdf) {
      DWORD code = 1;
      ok = WaitForSingleObject(pi.hProcess, 10000) == WAIT_OBJECT_0 &&
           GetExitCodeProcess(pi.hProcess, &code) && code == 0;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  }
  if (pdf)
    DeleteFileW(temp);
  if (!ok)
    MessageBox(win,
               L"Could not complete this action. Check pulse-cloud.exe, the measurements and "
               L"output folder.",
               L"Pulse", MB_ICONERROR);
}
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

constexpr int W = 1000, H = 690;
constexpr COLORREF bg = RGB(12, 15, 19), card = RGB(23, 28, 34), line = RGB(45, 53, 61),
                   white = RGB(240, 244, 247), muted = RGB(162, 175, 189),
                   lime = RGB(188, 248, 112), ink = RGB(19, 31, 24), aqua = RGB(114, 215, 221);
constexpr COLORREF accents[] = {lime, aqua, RGB(187, 169, 255), RGB(255, 188, 121)};
static double scale = 1;
static int px(double d) { return (int)(scale * d + .5); }
static HFONT fonts[50][2];
static HDC dc;
static void box(int x, int y, int w, int h, COLORREF c, int radius = 0) {
  SetDCBrushColor(dc, c);
  SelectObject(dc, GetStockObject(DC_BRUSH));
  SelectObject(dc, GetStockObject(NULL_PEN));
  if (radius)
    RoundRect(dc, px(x), px(y), px(x + w) + 1, px(y + h) + 1, px(radius * 2), px(radius * 2));
  else {
    RECT r = {px(x), px(y), px(x + w), px(y + h)};
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
  }
}
static void txt(int x, int y, int width, int height, COLORREF color, const wchar_t *s, int bold = 0,
                UINT align = DT_LEFT) {
  HFONT &font = fonts[height][bold];
  if (!font)
    font = CreateFontW(-px(height), 0, 0, 0, bold ? 650 : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                       CLEARTYPE_QUALITY, 0, L"Segoe UI");
  SelectObject(dc, font);
  SetTextColor(dc, color);
  RECT r = {px(x), px(y), px(x + width), px(y + height + 9)};
  DrawTextW(dc, s, -1, &r, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX | align);
}
static void stroke(int x, int y, int x2, int y2, COLORREF c, int weight = 1) {
  HPEN pen = CreatePen(PS_SOLID, px(weight), c);
  auto old = SelectObject(dc, pen);
  MoveToEx(dc, px(x), px(y), NULL);
  LineTo(dc, px(x2), px(y2));
  SelectObject(dc, old);
  DeleteObject(pen);
}
static void terrain() {
  for (int i = 0; i < 23; i++) {
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(50 + i * 5, 84 + i * 7, 49 + i * 3));
    auto old = SelectObject(dc, pen);
    for (int x = 0; x <= 520; x += 2) {
      double a = (x - 302 - i * 4.) / 78, b = (x - 148 + i * 1.4) / 52;
      double y = 178 + i * 2.7 - (91 - i * 1.7) * exp(-a * a) - 36 * exp(-b * b) +
                 8 * sin(.044 * x + i * .2) + 3 * sin(.103 * x - i * .15);
      y = 177 + (y - 177) * fmin(1., x / 130.);
      if (!x)
        MoveToEx(dc, px(429), px(y), NULL);
      else
        LineTo(dc, px(429 + x), px(y));
    }
    SelectObject(dc, old);
    DeleteObject(pen);
  }
}
struct Hit {
  int id, x, y, w, h;
};
static Hit hits[40];
static int nh, focus = -1, hover = -1;
static int hitAt(int x, int y) {
  for (int i = nh - 1; i >= 0; i--) {
    auto r = hits[i];
    if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
      return r.id;
  }
  return -1;
}
static void area(int id, int x, int y, int w, int h) {
  if (id >= 0 && nh < 40)
    hits[nh++] = {id, x, y, w, h};
}
static void button(int id, int x, int y, int w, int h, const wchar_t *s, bool primary = false) {
  area(id, x, y, w, h);
  COLORREF c = primary ? (hover == id ? RGB(210, 255, 155) : lime)
                       : (hover == id && id >= 0 ? RGB(60, 72, 80) : RGB(39, 47, 55));
  box(x, y, w, h, c, 8);
  txt(x, y + (h - 20) / 2, w, 15, primary ? ink : id < 0 ? muted : white, s, 1, DT_CENTER);
}
static void icon(int g, int x, int y) {
  COLORREF c = accents[g];
  auto l = [&](int a, int b, int d, int e) { stroke(x + a, y + b, x + d, y + e, c, 2); };
  if (g == 0) {
    box(x + 4, y + 4, 18, 18, c, 3);
    box(x + 6, y + 6, 14, 14, card, 2);
    box(x + 10, y + 10, 6, 6, c);
    for (int i = 8; i < 21; i += 5) {
      l(i, 1, i, 5);
      l(i, 21, i, 25);
      l(1, i, 5, i);
      l(21, i, 25, i);
    }
  } else if (g == 1) {
    l(2, 7, 13, 1);
    l(13, 1, 24, 7);
    l(24, 7, 13, 13);
    l(13, 13, 2, 7);
    l(2, 7, 2, 19);
    l(24, 7, 24, 19);
    l(13, 13, 13, 25);
    l(2, 19, 13, 25);
    l(13, 25, 24, 19);
  } else if (g == 2) {
    box(x, y + 5, 26, 15, c, 2);
    box(x + 2, y + 7, 22, 11, card);
    for (int i = 5; i < 25; i += 5) {
      l(i, 10, i, 15);
      l(i, 19, i, 23);
    }
  } else {
    box(x + 1, y + 3, 24, 21, c, 4);
    box(x + 3, y + 5, 20, 17, card, 2);
    l(2, 15, 23, 15);
    l(6, 19, 10, 19);
    l(18, 19, 20, 19);
  }
}
static void tile(int g, int x, int y) {
  bool on = enabled[g], working = active >= 0 && groupOf(active) == g;
  int id = 10 + g;
  if (!busy)
    area(id, x, y, 462, 165);
  COLORREF accent = on ? accents[g] : muted;
  box(x, y, 462, 165, working ? accent : hover == id && !busy ? muted : line, 13);
  box(x + 1, y + 1, 460, 163, card, 12);
  icon(g, x + 19, y + 16);
  txt(x + 58, y + 15, 260, 19, on ? white : muted, groups[g], 1);
  box(x + 402, y + 18, 40, 21, on ? accent : line, 11);
  box(x + (on ? 424 : 405), y + 21, 15, 15, on ? bg : muted, 8);
  const wchar_t *sub[] = {sys.processor, record.count[3] ? record.device : sys.gpu, sys.capacity,
                          sys.volume};
  txt(x + 20, y + 50, 424, 14, muted, sub[g]);
  box(x + 20, y + 79, 422, 1, line);
  for (int i = beginAt[g]; i < beginAt[g + 1]; i++) {
    int k = i - beginAt[g];
    int xx = x + 20 + (k % 2) * 215, yy = y + 92 + (k / 2) * 32;
    wchar_t val[64];
    resultText(record, i, val, true);
    if (active == i)
      copyText(val, L"Running");
    if (g == 1) {
      txt(xx, yy, 170, 14, muted, jobs[i]);
      txt(xx, yy + 21, 215, 18, white, val, 1);
      txt(xx + 216, yy, 200, 14, muted, L"Graphics API");
      txt(xx + 216, yy + 21, 200, 17, white, L"Direct3D 11", 1);
    } else {
      txt(xx, yy, 107, 13, muted, jobs[i]);
      txt(xx + 94, yy - 1, 108, 14, active == i ? lime : white, val, 1, DT_RIGHT);
    }
  }
}
static void dashboard() {
  box(32, 83, 936, 171, RGB(23, 36, 30), 14);
  terrain();
  wchar_t info[120];
  if (testing || rendering)
    copyText(info, L"SEPARATE WORKLOAD");
  else if (busy)
    fmt(info, 120, L"PASS  %d / %d      •      %d OF %d COMPLETE", passIndex + 1, plan.passes,
        completed, total);
  else if (completed)
    fmt(info, 120, L"LAST RUN     /     %ls", record.date);
  else
    copyText(info, L"PERFORMANCE SUITE    /    WINDOWS x64");
  txt(55, 101, 450, 13, lime, info, 1);
  txt(54, 125, 438, 30, white, message, 1);
  button(4, 55, 185, 173, 44, busy ? stopped() ? L"Stopping…" : L"Stop run" : L"Run benchmark",
         true);
  button(busy ? -1 : 5, 240, 185, 138, 44, extended ? L"Extended    ↕" : L"Quick    ↕");
  if (!busy && completed && !record.interrupted)
    button(17, 757, 185, 186, 44, L"View scores  →");
  if (total && !testing && !rendering)
    box(52, 247, 896 * completed / total, 3, lime);
  int n = 0;
  for (int i = 0; i < 4; i++)
    if (enabled[i])
      n += beginAt[i + 1] - beginAt[i];
  fmt(info, 120, L"Hardware tests    /    %d selected", n);
  txt(33, 271, 365, 18, white, info, 1);
  txt(382, 273, 584, 14, muted,
      extended ? L"3 passes   •   2 s compute samples   •   512 MiB file per pass"
               : L"1 pass   •   1 s compute samples   •   128 MiB temporary file",
      0, DT_RIGHT);
  for (int i = 0; i < 4; i++)
    tile(i, 32 + (i % 2) * 474, 308 + (i / 2) * 177);
  txt(33, 660, 690, 14, muted,
      L"Select a card to include or skip it. Readings remain visible until the next run.");
  txt(732, 660, 234, 14, lime, L"Choose storage folder  →", 1, DT_RIGHT);
  if (!busy)
    area(6, 730, 652, 236, 34);
}
static void hardware() {
  txt(32, 92, 900, 29, white, L"System details", 1);
  txt(32, 137, 900, 16, muted, L"Hardware available to this app on Windows");
  const wchar_t *keys[] = {L"Processor",   L"CPU topology", L"Graphics adapter", L"Memory",
                           L"Motherboard", L"BIOS version", L"Storage volume",   L"Test folder"};
  const wchar_t *data[] = {sys.processor,   sys.cores, sys.gpu,    sys.capacity,
                           sys.motherboard, sys.bios,  sys.volume, sys.location};
  box(32, 183, 936, 393, card, 12);
  for (int i = 0; i < 8; i++) {
    int y = 198 + i * 49;
    txt(54, y, 190, 16, muted, keys[i]);
    txt(254, y, 685, 16, white, data[i], 1);
    if (i < 7)
      box(54, y + 33, 890, 1, line);
  }
  button(!busy && gpuCount > 1 ? 60 : -1, 32, 594, 205, 46,
         gpuCount > 1 ? L"Switch GPU  →"
         : gpuCount   ? L"One GPU detected"
                      : L"No GPU detected");
  button(!busy ? 62 : -1, 250, 594, 203, 46, L"SMART health");
  txt(33, 660, 900, 14, muted,
      L"GPU selection applies to new runs. SMART readings require smartmontools and drive access.");
  button(busy ? -1 : 6, 750, 594, 217, 46, L"Choose test folder");
}
static void results() {
  txt(32, 87, 650, 28, white, L"Benchmark results", 1);
  if (completed && !record.interrupted)
    button(!busy ? 61 : -1, 587, 89, 160, 41, L"Save PDF");
  button(17, 760, 89, 208, 41, L"View scores  →");
  if (!record.config.passes) {
    txt(33, 140, 900, 17, muted, L"Run a benchmark to see measurements here.");
    button(0, 33, 194, 190, 42, L"Back to overview", true);
    return;
  }
  wchar_t text[180];
  fmt(text, 180, L"%ls    /    %ls    /    %ls", record.date,
      record.config.passes == 3 ? L"Extended" : L"Quick",
      record.interrupted               ? L"Stopped"
      : busy && !rendering && !testing ? L"In progress"
                                       : L"Finished");
  txt(33, 128, 910, 15, muted, text);
  box(32, 168, 936, 469, card, 12);
  const wchar_t *names[] = {L"COMPONENT", L"TEST",   L"UNIT",   L"PASS 1",
                            L"PASS 2",    L"PASS 3", L"MEDIAN", L"SPREAD"};
  int x[] = {49, 164, 323, 411, 517, 623, 729, 835};
  for (int i = 0; i < 8; i++)
    txt(x[i], 182, i < 3 ? 115 : 105, 13, i == 6 ? lime : muted, names[i], 1,
        i < 3 ? DT_LEFT : DT_RIGHT);
  for (int i = 0; i < N; i++) {
    int g = groupOf(i), y = 219 + 35 * i;
    if (i == beginAt[g]) {
      box(50, y - 9, 892, 1, line);
      txt(x[0], y, 110, 15, accents[g], groups[g], 1);
    }
    txt(x[1], y, 155, 15, white, jobs[i]);
    txt(x[2], y, 95, 14, muted, units[i]);
    for (int j = 0; j < 3; j++) {
      if (j < record.count[i] && record.sample[i][j] > 0)
        fmt(text, 180, L"%.2f", record.sample[i][j]);
      else
        copyText(text, L"—");
      txt(x[j + 3], y, 105, 15, muted, text, 0, DT_RIGHT);
    }
    resultText(record, i, text, false);
    if (!record.config.enabled[g])
      copyText(text, L"Skipped");
    txt(x[6], y, 105, 15, record.loss[i] >= 10 ? accents[3] : white, text, 1, DT_RIGHT);
    double variation = record.spread(i);
    if (variation >= 0)
      fmt(text, 180, L"%.1f%%", variation);
    else
      copyText(text, L"—");
    txt(x[7], y, 105, 15, variation > 10 ? accents[3] : muted, text, 0, DT_RIGHT);
  }
  int worst = -1;
  for (int i = 0; i < N; i++)
    if (record.loss[i] >= 10 && (worst < 0 || record.loss[i] > record.loss[worst]))
      worst = i;
  if (worst >= 0) {
    fmt(text, 180,
        L"Possible regression of 10%% or more. Largest change in %ls  %+.1f%% "
        L"vs recent runs.",
        jobs[worst], (worst == 7 ? 1 : -1) * record.loss[worst]);
    txt(32, 652, 937, 14, accents[3], text);
    return;
  }
  txt(32, 652, 930, 14, muted,
      record.config.passes == 3
          ? L"Spread = range / median. Over 10% is highlighted. Try another run with fewer "
            L"background tasks."
          : L"Lower latency is better. Choose Extended to see how much three measurements vary.");
}
struct Reading {
  double cpu, ram, read, write;
};
static Reading readings[61];
static int samples;
static u64 ticks(FILETIME t) { return ((u64)t.dwHighDateTime << 32) | t.dwLowDateTime; }
static void sampleSystem() {
  static u64 lastIdle, lastTotal, rd, wr;
  static double prev;
  FILETIME i, k, u;
  IO_COUNTERS io = {};
  MEMORYSTATUSEX mem = {};
  mem.dwLength = sizeof(mem);
  if (!GetSystemTimes(&i, &k, &u) || !GlobalMemoryStatusEx(&mem) ||
      !GetProcessIoCounters(GetCurrentProcess(), &io))
    return;
  double t = now();
  u64 total = ticks(k) + ticks(u), idle = ticks(i);
  if (prev && t > prev && total > lastTotal) {
    if (samples == 61) {
      memmove(readings, readings + 1, 60 * sizeof(Reading));
      samples--;
    }
    readings[samples++] = {fmax(0., 100. - 100. * (idle - lastIdle) / (total - lastTotal)),
                           100. * (1. - (double)mem.ullAvailPhys / mem.ullTotalPhys),
                           (io.ReadTransferCount - rd) / 1e6 / (t - prev),
                           (io.WriteTransferCount - wr) / 1e6 / (t - prev)};
  }
  prev = t;
  lastTotal = total;
  lastIdle = idle;
  rd = io.ReadTransferCount;
  wr = io.WriteTransferCount;
}
static void graph(int x, int y, const wchar_t *name, COLORREF c, double Reading::*value,
                  bool percent) {
  box(x, y, 462, 211, card, 12);
  txt(x + 20, y + 16, 260, 17, white, name, 1);
  if (!samples) {
    txt(x + 20, y + 90, 405, 16, muted, L"Waiting for system counters…");
    return;
  }
  double peak = 0, avg = 0;
  for (int j = 0; j < samples; j++) {
    double a = readings[j].*value;
    peak = fmax(peak, a);
    avg += a;
  }
  double top = percent ? 100 : fmax(1, peak * 1.05);
  wchar_t v[90];
  fmt(v, 90, L"%.1f %ls", readings[samples - 1].*value, percent ? L"%" : L"MB/s");
  txt(x + 260, y + 13, 181, 20, c, v, 1, DT_RIGHT);
  for (int j = 0; j < 5; j++)
    box(x + 20, y + 54 + 27 * j, 422, 1, line);
  int prev = 0;
  for (int j = 0; j < samples; j++) {
    int Y = y + 162 - (int)(108 * (readings[j].*value) / top), X = x + 440 - (samples - j - 1) * 7;
    if (j)
      stroke(X - 7, prev, X, Y, c, 2);
    if (j == samples - 1)
      box(X - 3, Y - 3, 6, 6, c, 3);
    prev = Y;
  }
  fmt(v, 90, L"Average   %.1f      /      Peak   %.1f", avg / samples, peak);
  txt(x + 20, y + 179, 426, 14, muted, v);
}
static void monitor() {
  txt(32, 88, 600, 29, white, L"Live monitor", 1);
  txt(33, 134, 926, 15, muted,
      L"Last 60 seconds    /    CPU and memory are system-wide. I/O tracks this process, including "
      L"cached transfers.");
  graph(32, 180, L"CPU usage", lime, &Reading::cpu, true);
  graph(506, 180, L"Physical memory", aqua, &Reading::ram, true);
  graph(32, 407, L"Pulse reads", accents[2], &Reading::read, false);
  graph(506, 407, L"Pulse writes", accents[3], &Reading::write, false);
  txt(32, 641, 692, 17, busy ? lime : muted, message, 1);
  button(4, 772, 631, 196, 44, busy ? L"Stop run" : L"Run benchmark", true);
}
struct Entry {
  wchar_t date[60], processor[160], gpu[160], drive;
  int passes;
  double score[N];
};
static_assert(sizeof(Entry) == 864 && offsetof(Entry, passes) == 764 &&
                  offsetof(Entry, score) == 768,
              "Update the history reader in cloud/client/desktop.go");
static Entry history[20];
static int runs, selected;
static wchar_t histPath[MAX_PATH];
static bool persisted;
static void loadHistory() {
  wchar_t dir[MAX_PATH] = {};
  if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, NULL, 0, dir)) ||
      wcslen(dir) > MAX_PATH - 35)
    return;
  wcscat(dir, L"\\PulseBench");
  CreateDirectoryW(dir, NULL);
  fmt(histPath, MAX_PATH, L"%ls\\runs21.dat", dir);
  FILE *f = _wfopen(histPath, L"rb");
  if (!f)
    return;
  Entry e;
  while (runs < 20 && fread(&e, sizeof(e), 1, f) == 1) {
    if (e.passes != 1 && e.passes != 3)
      break;
    e.date[59] = e.processor[159] = e.gpu[159] = 0;
    for (double &v : e.score)
      if (!isfinite(v) || v < 0 || v > 1e15)
        v = 0;
    history[runs++] = e;
  }
  fclose(f);
  persisted = true;
}
static void remember() {
  if (record.interrupted || !completed)
    return;
  memmove(history + 1, history, 19 * sizeof(Entry));
  if (runs < 20)
    runs++;
  selected = 0;
  Entry &e = history[0];
  e = {};
  copyText(e.date, record.date);
  copyText(e.processor, sys.processor);
  copyText(e.gpu, record.device);
  e.drive = record.location[0];
  e.passes = plan.passes;
  for (int j = 0; j < N; j++)
    e.score[j] = record.score(j);
  persisted = false;
  if (!histPath[0])
    return;
  wchar_t temp[MAX_PATH];
  fmt(temp, MAX_PATH, L"%ls.tmp", histPath);
  FILE *f = _wfopen(temp, L"wb");
  if (!f)
    return;
  bool wrote = fwrite(history, sizeof(Entry), runs, f) == (size_t)runs;
  if (!fclose(f) && wrote)
    persisted = MoveFileExW(temp, histPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
// Ratios only compare identical tests and profiles. All four groups receive
// equal weight, independent of how many measurements each group contains.
static Entry bases[2];
static bool details, volatileBase[2];
static int compareIndex;
static wchar_t scoreNotice[160];
static double ratio(const Entry &a, const Entry &b, int i) {
  if (a.passes != b.passes || !(a.score[i] > 0 && b.score[i] > 0))
    return 0;
  return i == 7 ? b.score[i] / a.score[i] : a.score[i] / b.score[i];
}
static double component(const Entry &a, const Entry &b, int group) {
  double sum = 0;
  for (int j = beginAt[group]; j < beginAt[group + 1]; j++) {
    double r = ratio(a, b, j);
    if (!r || !isfinite(r))
      return 0;
    sum += log(r);
  }
  return 1000. * exp(sum / (beginAt[group + 1] - beginAt[group]));
}
static double overall(const Entry &a, const Entry &b) {
  double sum = 0;
  for (int g = 0; g < 4; g++) {
    double v = component(a, b, g);
    if (!v)
      return 0;
    sum += log(v / 1000.);
  }
  return 1000. * exp(sum / 4.);
}
static bool usable(const Entry &e) {
  if ((e.passes != 1 && e.passes != 3) || !e.date[0] || !e.processor[0] || !e.gpu[0])
    return false;
  for (double v : e.score)
    if (!isfinite(v) || v < 0 || v > 1e15 || (v > 0 && v < .000001))
      return false;
  for (int g = 0; g < 4; g++)
    if (component(e, e, g) > 0)
      return true;
  return false;
}
static bool referencePath(int slot, wchar_t *out) {
  if (!histPath[0])
    return false;
  wcscpy(out, histPath);
  wchar_t *end = wcsrchr(out, 92);
  if (!end)
    return false;
  wcscpy(end + 1, slot ? L"ref3-e.dat" : L"ref3-q.dat");
  return true;
}
static void pin(const Entry &e) {
  int slot = e.passes == 3;
  bases[slot] = e;
  volatileBase[slot] = true;
  wchar_t path[MAX_PATH];
  if (!referencePath(slot, path))
    return;
  wchar_t tmp[MAX_PATH];
  fmt(tmp, MAX_PATH, L"%ls.tmp", path);
  FILE *f = _wfopen(tmp, L"wb");
  if (!f)
    return;
  bool done = fwrite(&e, sizeof(e), 1, f) == 1;
  if (!fclose(f) && done &&
      MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    volatileBase[slot] = false;
}
static void initialReferences() {
  for (int slot = 0; slot < 2; slot++) {
    wchar_t path[MAX_PATH];
    if (!referencePath(slot, path))
      continue;
    FILE *f = _wfopen(path, L"rb");
    if (f) {
      Entry e = {};
      bool ok = fread(&e, sizeof(e), 1, f) == 1;
      fclose(f);
      e.date[59] = e.processor[159] = e.gpu[159] = 0;
      if (ok && e.passes == (slot ? 3 : 1) && usable(e))
        bases[slot] = e;
    }
  }
  for (int i = runs - 1; i >= 0; i--) {
    const Entry &e = history[i];
    if (!bases[e.passes == 3].passes && usable(e) && overall(e, e))
      pin(e);
  }
}
static void afterRun() {
  if (!runs || record.interrupted || !completed)
    return;
  compareIndex = 0;
  details = false;
  scoreNotice[0] = 0;
  auto &e = history[0];
  for (int i = 0; i < N; i++) {
    if (!e.score[i])
      continue;
    double recent[5];
    int n = 0;
    for (int k = 1; k < runs && n < 5; k++) {
      const Entry &old = history[k];
      if (old.passes != e.passes || !old.score[i] || wcscmp(e.processor, old.processor) ||
          (i == 3 && wcscmp(e.gpu, old.gpu)) ||
          (i >= 8 && (e.drive != old.drive || record.location[1] != L':')))
        continue;
      int p = n++;
      while (p && recent[p - 1] > old.score[i]) {
        recent[p] = recent[p - 1];
        --p;
      }
      recent[p] = old.score[i];
    }
    if (n >= 3) {
      double baseline = (recent[(n - 1) / 2] + recent[n / 2]) * .5;
      record.loss[i] = 100 * (i == 7 ? e.score[i] - baseline : baseline - e.score[i]) / baseline;
    }
  }
  if (usable(e) && !bases[e.passes == 3].passes)
    pin(e);
}
// Accept the original Pulse suite CSV with ordinary or escaped quoted fields.
static bool splitRow(char *row, char **cols, int count) {
  char *p = row;
  for (int i = 0; i < count; i++) {
    cols[i] = p;
    char *w = p;
    if (*p == '"') {
      p++;
      for (;;) {
        if (!*p)
          return false;
        if (*p == '"') {
          p++;
          if (*p != '"')
            break;
        }
        *w++ = *p++;
      }
    } else
      while (*p && *p != ',') {
        if (*p == '"')
          return false;
        *w++ = *p++;
      }
    if (i + 1 < count) {
      if (*p != ',')
        return false;
      p++;
    } else if (*p)
      return false;
    *w = 0;
  }
  return true;
}
static bool parsePositive(const char *s, double &x) {
  char *end = nullptr;
  x = strtod(s, &end);
  return end && *end == 0 && end != s && isfinite(x) && x >= .000001 && x <= 1e15;
}
static bool readSuite(FILE *f, Entry &out) {
  const char *header =
      "Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume";
  char row[8192], *cols[14];
  int rows = 0;
  bool visited[N] = {};
  out = {};
  if (fseek(f, 0, SEEK_END) || ftell(f) > 100000 || fseek(f, 0, SEEK_SET))
    return false;
  if (!fgets(row, sizeof(row), f))
    return false;
  row[strcspn(row, "\r\n")] = 0;
  if (strcmp(row + (strncmp(row, "\xef\xbb\xbf", 3) ? 0 : 3), header))
    return false;
  while (fgets(row, sizeof(row), f)) {
    row[strcspn(row, "\r\n")] = 0;
    if (!row[0])
      continue;
    if (rows == N || !splitRow(row, cols, 14))
      return false;
    auto get = [&](int index, wchar_t *dest, int n) {
      return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, cols[index], -1, dest, n) > 0;
    };
    wchar_t name[64], group[64], unit[64], date[60], processor[160], device[160];
    if (!get(0, date, 60) || !get(1, group, 64) || !get(2, name, 64) || !get(3, unit, 64) ||
        !get(11, processor, 160) || !get(12, device, 160))
      return false;
    int i = 0;
    while (i < N && wcscmp(jobs[i], name))
      i++;
    if (i == N || visited[i] || wcscmp(group, groups[groupOf(i)]) || wcscmp(unit, units[i]))
      return false;
    visited[i] = true;
    int passes = !strcmp(cols[10], "Quick") ? 1 : !strcmp(cols[10], "Extended") ? 3 : 0;
    if (!passes || strlen(cols[13]) > 2)
      return false;
    if (!rows) {
      copyText(out.date, date);
      copyText(out.processor, processor);
      copyText(out.gpu, device);
      out.passes = passes;
      out.drive = cols[13][0];
    }
    if (out.passes != passes || wcscmp(out.date, date) || wcscmp(out.processor, processor) ||
        wcscmp(out.gpu, device) || out.drive != cols[13][0])
      return false;
    rows++;
    if (!strcmp(cols[8], "Unavailable") && !cols[4][0])
      continue;
    if (strcmp(cols[8], "OK") || !parsePositive(cols[4], out.score[i]))
      return false;
    Record check = {};
    check.count[i] = passes;
    for (int j = 0; j < passes; j++)
      if (!parsePositive(cols[5 + j], check.sample[i][j]))
        return false;
    if (fabs(check.score(i) - out.score[i]) > .00001)
      return false;
  }
  return !ferror(f) && usable(out);
}
static void setReference(const Entry &e) {
  if (!usable(e)) {
    copyText(scoreNotice, L"No complete component was measured in this run.");
    tab = 7;
    return;
  }
  pin(e);
  scoreNotice[0] = 0;
  details = false;
  tab = 7;
  compareIndex = 0;
  while (compareIndex < runs && history[compareIndex].passes != e.passes)
    compareIndex++;
  if (compareIndex == runs) {
    compareIndex = 0;
    extended = e.passes == 3;
    fmt(scoreNotice, 160, L"%ls reference set. Run that profile from Overview to compare.",
        extended ? L"Extended" : L"Quick");
  }
}
static void importReference() {
  wchar_t path[MAX_PATH] = {};
  OPENFILENAMEW o = {};
  o.lStructSize = sizeof(o);
  o.hwndOwner = win;
  o.lpstrFile = path;
  o.nMaxFile = MAX_PATH;
  o.lpstrTitle = L"Set reference from a Pulse suite CSV";
  o.lpstrFilter = L"Pulse suite CSV\0*.csv\0";
  o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetOpenFileNameW(&o))
    return;
  FILE *f = _wfopen(path, L"rb");
  Entry e = {};
  bool ok = f && readSuite(f, e);
  if (f)
    fclose(f);
  if (!ok) {
    MessageBox(win,
               L"Select an unedited Pulse suite CSV from Results with at least one complete "
               L"component. Stopped runs and other report types cannot be imported.",
               L"Cannot set reference", MB_ICONWARNING);
    return;
  }
  setReference(e);
}
static bool writeScore(const wchar_t *path) {
  const Entry &a = history[compareIndex], &b = bases[a.passes == 3];
  if (!b.passes)
    return false;
  FILE *f = _wfopen(path, L"wb");
  if (!f)
    return false;
  fputs("Profile,Component,Test,Unit,Current,Reference,Index_1000,Run,Reference_run,Current_CPU,"
        "Current_GPU,Reference_CPU,Reference_GPU\r\n",
        f);
  auto metadata = [&]() {
    const wchar_t *fields[] = {a.date, b.date, a.processor, a.gpu, b.processor, b.gpu};
    for (auto s : fields) {
      char buf[1024] = {};
      WideCharToMultiByte(CP_UTF8, 0, s, -1, buf, sizeof(buf), nullptr, nullptr);
      fputs(",\"", f);
      if (*buf && strchr("=+-@\t\r ", *buf))
        fputc(39, f);
      for (auto p = buf; *p; p++) {
        if (*p == '"')
          fputc('"', f);
        fputc(*p, f);
      }
      fputc('"', f);
    }
    fputs("\r\n", f);
  };
  auto profile = a.passes == 1 ? "Quick" : "Extended";
  for (int i = 0; i < N; i++) {
    fprintf(f, "%s,%ls,%ls,%ls,", profile, groups[groupOf(i)], jobs[i], units[i]);
    if (a.score[i])
      fprintf(f, "%.5f", a.score[i]);
    fputc(',', f);
    if (b.score[i])
      fprintf(f, "%.5f", b.score[i]);
    fputc(',', f);
    if (ratio(a, b, i))
      fprintf(f, "%.3f", 1000 * ratio(a, b, i));
    metadata();
  }
  for (int g = 0; g <= 4; g++) {
    double score = g == 4 ? overall(a, b) : component(a, b, g);
    fprintf(f, "%s,%ls,Summary,,,,", profile, g == 4 ? L"Overall" : groups[g]);
    if (score)
      fprintf(f, "%.3f", score);
    metadata();
  }
  bool ok = !ferror(f);
  return !fclose(f) && ok;
}
static bool canScore() { return runs && bases[history[compareIndex].passes == 3].passes; }
static void scorePage() {
  wchar_t t[260];
  txt(32, 88, 345, 27, white, L"Performance scores", 1);
  button(runs ? 53 : -1, 397, 87, 148, 41, details ? L"Summary" : L"Test details");
  button(14, 557, 87, 158, 41, L"Choose run");
  button(busy ? -1 : 51, 727, 87, 241, 41, L"Import reference CSV", true);
  if (!runs) {
    box(32, 162, 936, 279, card, 15);
    txt(58, 190, 830, 23, lime, L"Start with a measured reference", 1);
    txt(58, 239, 864, 16, white,
        L"Run all 12 tests to establish 1,000 points for this PC, or import another PC’s Pulse "
        L"results first.");
    txt(58, 275, 854, 16, muted,
        L"Use Extended for three samples per test. Quick and Extended scores use separate "
        L"references.");
    txt(58, 311, 846, 15, aqua, scoreNotice);
    button(0, 58, 364, 201, 45, L"Go to Overview", true);
    return;
  }
  const Entry &a = history[compareIndex], &b = bases[a.passes == 3];
  bool ready = b.passes != 0;
  double index = overall(a, b);
  bool same = ready && !wcscmp(a.date, b.date) && !wcscmp(a.processor, b.processor) &&
              !memcmp(a.score, b.score, sizeof(a.score));
  fmt(t, 260, L"%ls    /    %ls", a.passes == 3 ? L"Extended medians" : L"Quick measurements",
      same ? L"This run is the reference" : L"1,000 points = reference performance");
  txt(33, 139, 930, 15, muted, t);
  if (details) {
    box(32, 179, 936, 424, card, 12);
    const wchar_t *titles[] = {L"COMPONENT", L"TEST", L"UNIT", L"RUN", L"REFERENCE", L"POINTS"};
    int left[] = {52, 193, 375, 495, 646, 797};
    for (int j = 0; j < 6; j++)
      txt(left[j], 193, 138, 13, muted, titles[j], 1, j < 3 ? DT_LEFT : DT_RIGHT);
    for (int i = 0; i < N; i++) {
      int y = 228 + 31 * i, g = groupOf(i);
      if (i == beginAt[g]) {
        box(52, y - 8, 890, 1, line);
        txt(52, y, 130, 15, accents[g], groups[g], 1);
      }
      txt(193, y, 177, 15, white, jobs[i]);
      txt(375, y, 115, 15, muted, units[i]);
      double vals[] = {a.score[i], b.score[i], 1000 * ratio(a, b, i)};
      for (int j = 0; j < 3; j++) {
        if (vals[j])
          fmt(t, 260, j == 2 ? L"%.0f" : L"%.2f", vals[j]);
        else
          copyText(t, L"—");
        txt(left[j + 3], y, 138, 15, j == 2 ? lime : white, t, 1, DT_RIGHT);
      }
    }
  } else {
    box(32, 175, 936, 140, RGB(23, 36, 30), 14);
    txt(54, 194, 261, 13, lime, L"OVERALL INDEX", 1);
    if (index)
      fmt(t, 260, L"%.0f", index);
    else
      copyText(t, L"—");
    txt(52, 214, 238, 42, white, t, 1);
    if (index)
      fmt(t, 260, L"%+.1f%% vs reference", index / 10 - 100);
    else
      copyText(t, L"Needs all 12 tests");
    txt(54, 274, 260, 15, index && index >= 1000 ? lime : muted, t, 1);
    for (int g = 0; g < 4; g++) {
      int x = 311 + g * 161;
      double pts = component(a, b, g);
      txt(x, 197, 147, 15, muted, groups[g], 1);
      if (pts)
        fmt(t, 260, L"%.0f", pts);
      else
        copyText(t, L"—");
      txt(x, 225, 150, 26, white, t, 1);
      box(x, 275, 136, 6, line, 3);
      if (pts)
        box(x, 275, (int)fmin(136., pts * .068), 6, accents[g], 3);
      box(x + 67, 271, 2, 14, white);
    }
    for (int i = 0; i < 2; i++) {
      const Entry &e = i ? b : a;
      int x = 32 + i * 475;
      box(x, 334, 461, 191, card, 12);
      txt(x + 20, 351, 403, 14, i ? aqua : lime,
          i ? L"REFERENCE   /   1,000 POINTS" : L"SELECTED RUN", 1);
      if (!e.passes) {
        txt(x + 20, 393, 420, 16, white, L"Choose a reference from History or import a CSV.");
      } else {
        txt(x + 20, 381, 421, 17, white, e.date, 1);
        txt(x + 20, 418, 421, 15, white, e.processor);
        txt(x + 20, 448, 421, 15, white, e.gpu);
        fmt(t, 260, L"Storage   %lc:     /     %ls", e.drive ? e.drive : L'?',
            e.passes == 1 ? L"Quick" : L"Extended");
        txt(x + 20, 481, 421, 14, muted, t);
      }
    }
    txt(33, 547, 930, 15, white,
        L"The four components count equally. Each uses the geometric mean of its test ratios, with "
        L"latency inverted.");
    txt(33, 578, 930, 14, muted,
        L"Bars mark 1,000 at the midpoint and cap at 2,000. Dashes indicate missing tests. Compare "
        L"scores using the same reference.");
  }
  const wchar_t *hint = volatileBase[a.passes == 3]
                            ? L"Reference is available for this session only."
                            : L"Use Results to share a suite CSV with another PC. Export here to "
                              L"save this comparison.";
  txt(33, 632, 933, 15, scoreNotice[0] ? accents[3] : muted, scoreNotice[0] ? scoreNotice : hint);
}

static void past() {
  txt(32, 90, 400, 27, white, L"Run history", 1);
  if (!runs) {
    txt(32, 151, 900, 17, muted,
        L"Finish a run to save it here. Pulse keeps up to 20 runs locally.");
    return;
  }
  wchar_t t[160];
  fmt(t, 160, L"%d of %d   /   %ls", selected + 1, runs,
      persisted ? L"Saved locally" : L"Session only");
  txt(33, 131, 640, 15, muted, t);
  button(busy ? -1 : 52, 308, 94, 149, 42, L"View scores");
  button(busy ? -1 : 50, 469, 94, 207, 42, L"Set as reference");
  button(selected ? 20 : -1, 693, 94, 128, 42, L"Newer");
  button(selected + 1 < runs ? 21 : -1, 836, 94, 131, 42, L"Older");
  Entry &a = history[selected];
  Entry *b = selected + 1 < runs ? history + selected + 1 : NULL;
  box(32, 170, 936, 440, card, 12);
  txt(51, 187, 260, 14, muted, L"TEST   /   UNIT", 1);
  for (int k = 0; k < (b ? 2 : 1); k++) {
    Entry &e = history[selected + k];
    fmt(t, 160, L"%ls  •  %ls", e.date, e.passes == 1 ? L"Quick" : L"Extended");
    txt(311 + 239 * k, 186, 228, 13, k ? muted : white, t, 1, DT_RIGHT);
  }
  txt(803, 187, 140, 14, muted, L"CHANGE", 1, DT_RIGHT);
  for (int j = 0; j < N; j++) {
    int y = 225 + j * 31, g = groupOf(j);
    if (j == beginAt[g])
      box(51, y - 8, 891, 1, line);
    fmt(t, 160, L"%ls   /   %ls", jobs[j], units[j]);
    txt(51, y, 292, 15, accents[g], t);
    for (int k = 0; k < (b ? 2 : 1); k++) {
      double v = history[selected + k].score[j];
      if (v)
        fmt(t, 160, L"%.2f", v);
      else
        copyText(t, L"—");
      txt(350 + k * 239, y, 189, 15, k ? muted : white, t, 1, DT_RIGHT);
    }
    if (b && a.passes == b->passes && a.score[j] && b->score[j] &&
        !wcscmp(a.processor, b->processor) && (g != 3 || a.drive == b->drive) &&
        (g != 1 || !wcscmp(a.gpu, b->gpu))) {
      double d = 100 * (a.score[j] / b->score[j] - 1);
      fmt(t, 160, L"%+.1f%%", d);
      txt(800, y, 143, 15,
          fabs(d) < .05              ? muted
          : (j == 7 ? d < 0 : d > 0) ? lime
                                     : accents[3],
          t, 1, DT_RIGHT);
    }
  }
  txt(32, 637, 728, 14, muted,
      L"Green indicates improvement over the prior run. Comparisons require matching profiles.");
  button(!busy && persisted ? 63 : -1, 775, 624, 192, 42, L"Sync history…");
}

static void orbit() {
  box(32, 87, 936, 183, RGB(28, 30, 48), 15);
  txt(55, 108, 600, 13, aqua, L"DIRECTX 12     /     3D GRAPHICS", 1);
  txt(54, 132, 340, 38, white, L"Orbit", 1);
  txt(55, 187, 566, 16, white, L"Reflective surfaces, rotating rings and procedural lighting.");
  txt(55, 222, 585, 14, muted, sys.gpu);
  for (int k = 0; k < 5; k++) {
    double a = k * .66;
    int ox = 0, oy = 0;
    for (int i = 0; i <= 100; i++) {
      double t = i * .06283185;
      int x = 808 + int(108 * cos(t) * cos(a) - 31 * sin(t) * sin(a)),
          y = 177 + int(70 * cos(t) * sin(a) + 29 * sin(t) * cos(a));
      if (i)
        stroke(ox, oy, x, y, accents[k % 4], 2);
      ox = x;
      oy = y;
    }
  }
  box(790, 159, 36, 36, accents[3], 18);
  const wchar_t *res[] = {L"1080p", L"1440p", L"4K UHD"};
  for (int j = 0; j < 3; j++) {
    int x = 33 + 118 * j;
    bool on = j == resolution;
    box(x, 291, 108, 44, on ? aqua : card, 8);
    txt(x, 303, 108, 15, on ? bg : white, res[j], 1, DT_CENTER);
    if (!busy)
      area(31 + j, x, 291, 108, 44);
  }
  txt(411, 303, 317, 15, muted, L"1 s warm-up   /   15 s capture");
  button(busy && !rendering ? -1 : 30, 743, 291, 225, 44,
         rendering ? L"Stop scene" : L"Run 3D benchmark", true);
  const wchar_t *keys[] = {L"Average FPS", L"1% low FPS", L"Mean frame time", L"99th percentile"};
  for (int i = 0; i < 4; i++) {
    int x = 32 + i * 237;
    box(x, 360, 225, 94, card, 10);
    txt(x + 17, 375, 202, 15, muted, keys[i]);
    wchar_t val[80] = L"—";
    if (hasScene) {
      double data[] = {scene.fps, scene.low, scene.mean, scene.slow};
      fmt(val, 80, L"%.2f%ls", data[i], i > 1 ? L" ms" : L"");
    }
    txt(x + 17, 399, 203, 24, white, val, 1);
  }
  box(32, 474, 936, 143, card, 10);
  if (hasScene) {
    wchar_t note[140];
    fmt(note, 140, L"Frame times    /    %d × %d    /    %d frames", scene.width, scene.height,
        scene.frames);
    txt(50, 485, 631, 15, white, note, 1);
    double peak = 1;
    for (int i = 0; i < scene.frames; i++)
      peak = fmax(peak, scene.ms[i]);
    fmt(note, 140, L"Peak   %.2f ms", peak);
    txt(700, 485, 241, 15, muted, note, 0, DT_RIGHT);
    for (int i = 0; i < 900; i++) {
      int first = i * scene.frames / 900, last = (i + 1) * scene.frames / 900;
      double ms = scene.ms[first];
      for (int j = first + 1; j < last; j++)
        ms = fmax(ms, scene.ms[j]);
      int h = 1 + (int)(79 * ms / peak);
      box(50 + i, 601 - h, 1, h, ms > scene.slow ? accents[3] : aqua);
    }
  } else {
    txt(54, 499, 880, 18, white, rendering ? L"Rendering in a separate window…" : L"Frame times",
        1);
    txt(54, 538, 885, 15, muted,
        L"Keep the scene visible. Press Esc to stop. The preview scales to fit your screen.");
    txt(54, 566, 885, 15, muted,
        L"Use Export CSV on this tab to save individual frame timings after the run.");
  }
  txt(33, 643, 930, 15, muted,
      rendering ? L"Waiting for the 3D test to finish…"
      : scene.status[0]
          ? scene.status
          : L"Requires a DirectX 12 device. Results are separate from the main suite.");
}

static void stressPage() {
  txt(32, 85, 640, 28, white, L"Stress & stability", 1);
  txt(32, 130, 935, 15, muted,
      L"Verify CPU calculations, memory patterns or GPU output under sustained load. Combined runs "
      L"all three together.");
  for (int i = 0; i < 4; i++) {
    int x = 32 + i * 156;
    button(busy ? -1 : 40 + i, x, 169, 144, 43, modes[i], i == mode);
  }
  const wchar_t *times[] = {L"15 seconds", L"1 minute", L"5 minutes", L"15 minutes"};
  wchar_t t[180];
  fmt(t, 180, L"%ls   ↕", times[durationIndex]);
  button(busy ? -1 : 44, 656, 169, 150, 43, t);
  fmt(t, 180, L"Limit  %d °C  ↕", threshold);
  button(busy ? -1 : 45, 817, 169, 151, 43, t);
  box(32, 231, 936, 130, card, 12);
  txt(53, 248, 660, 20, white,
      armed           ? L"Temperature monitoring is incomplete"
      : load.state[0] ? load.state
                      : L"Ready for a supervised test",
      1);
  bool partial = (sensors() & needed(mode)) != needed(mode);
  txt(53, 284, 690, 14, partial ? accents[3] : muted,
      partial ? L"Missing readings disable some automatic stops. Monitor temperatures yourself."
              : L"Pulse will stop at the limit or if an active temperature reading is lost.");
  txt(53, 313, 680, 14, muted, L"Optional sensors via Libre Hardware Monitor. Press Esc to stop.");
  button(busy && !testing ? -1 : 46, 747, 266, 198, 49,
         testing ? L"Stop test"
         : armed ? L"Start anyway"
                 : L"Start stress test",
         true);
  if (load.n)
    box(51, 355, (int)(898 * fmin(1., load.rows[load.n - 1].elapsed / load.seconds)), 3, lime);
  for (int j = 0; j < 3; j++) {
    int x = 32 + 316 * j;
    box(x, 377, 304, 116, card, 12);
    const wchar_t *labels[] = {L"CPU batches", L"Memory passes", L"GPU batches"};
    txt(x + 18, 390, 265, 15, muted, labels[j]);
    if (load.n && wants(load.mode, j))
      fmt(t, 180, L"%ld", load.rows[load.n - 1].count[j]);
    else
      copyText(t, L"—");
    txt(x + 18, 412, 269, 23, accents[j], t, 1);
    int n = load.n;
    if (n > 1 && wants(load.mode, j)) {
      double rates[920] = {}, high = 1;
      for (int k = 1; k < n; k++) {
        const auto &a = load.rows[k - 1];
        const auto &b = load.rows[k];
        rates[k] = (b.count[j] - a.count[j]) / fmax(.15, b.elapsed - a.elapsed);
        high = fmax(high, rates[k]);
      }
      // Compare equal-length windows, excluding initialization and shutdown.
      if (n >= 9) {
        int span = (n - 3) / 3;
        auto rate = [&](int a, int b) {
          return (load.rows[b].count[j] - load.rows[a].count[j]) /
                 fmax(.01, load.rows[b].elapsed - load.rows[a].elapsed);
        };
        double first = rate(1, 1 + span), last = rate(n - 2 - span, n - 2);
        if (first > 0) {
          fmt(t, 180, L"%+.1f%% rate", 100 * (last / first - 1));
          txt(x + 143, 416, 143, 14, muted, t, 0, DT_RIGHT);
        }
      }
      int prev = 0;
      for (int k = 1; k < n; k++) {
        int y = 480 - (int)(32 * rates[k] / high);
        int xx = x + 18;
        if (k > 1)
          stroke(xx + 266 * (k - 2) / (n - 1), prev, xx + 266 * (k - 1) / (n - 1), y, accents[j],
                 2);
        prev = y;
      }
    }
  }
  box(32, 509, 936, 103, card, 12);
  for (int j = 0; j < 2; j++) {
    int temp = j ? gpuTemp : cpuTemp, peak = j ? load.peakGPU : load.peakCPU, x = 53 + j * 299;
    txt(x, 524, 268, 14, muted, j ? L"GPU temperature" : L"CPU temperature");
    if (temp)
      fmt(t, 180, L"%d °C", temp);
    else
      copyText(t, L"No sensor");
    txt(x, 552, 129, 19, white, t, 1);
    if (peak) {
      fmt(t, 180, L"Peak  %d °C", peak);
      txt(x + 120, 555, 158, 15, muted, t);
    }
  }
  txt(654, 524, 265, 14, muted, L"Last workload   /   elapsed");
  if (load.n)
    fmt(t, 180, L"%ls    %.1f / %d s", modes[load.mode], load.rows[load.n - 1].elapsed,
        load.seconds);
  else
    copyText(t, L"—");
  txt(654, 552, 299, 18, white, t, 1);
  txt(32, 636, 940, 14, muted,
      L"Charts show verified batches per second, scaled separately. A completed run cannot rule "
      L"out hardware faults.");
}

static void paint() {
  PAINTSTRUCT ps;
  HDC screen = BeginPaint(win, &ps);
  dc = CreateCompatibleDC(screen);
  HBITMAP image = CreateCompatibleBitmap(screen, px(W), px(H));
  auto old = SelectObject(dc, image);
  SetBkMode(dc, TRANSPARENT);
  nh = 0;
  box(0, 0, W, H, bg);
  int xs[] = {32, 41, 47, 55, 62, 68, 75}, ys[] = {33, 33, 17, 49, 28, 33, 33};
  for (int j = 0; j < 6; j++)
    stroke(xs[j], ys[j], xs[j + 1], ys[j + 1], lime, 3);
  txt(85, 15, 85, 27, white, L"Pulse", 1);
  txt(166, 24, 70, 13, lime, L"3.2", 1);
  const wchar_t *nav[] = {L"Overview", L"System",  L"Results", L"Monitor",
                          L"History",  L"3D test", L"Stress",  L"Scores"};
  for (int i = 0; i < 8; i++) {
    int x = 197 + 79 * i;
    int id = i >= 4 ? i + 10 : i;
    area(id, x, 8, 79, 50);
    txt(x, 23, 79, 14, i == tab ? lime : hover == id ? white : muted, nav[i], 1, DT_CENTER);
    if (tab == i)
      box(x + 8, 63, 63, 3, lime);
  }
  box(0, 66, W, 1, line);
  button((tab == 7   ? canScore()
          : tab == 6 ? load.n > 0
          : tab == 5 ? hasScene
                     : completed > 0) &&
                 !busy
             ? 7
             : -1,
         839, 13, 136, 40, L"Export CSV");
  if (!tab)
    dashboard();
  else if (tab == 1)
    hardware();
  else if (tab == 2)
    results();
  else if (tab == 3)
    monitor();
  else if (tab == 4)
    past();
  else if (tab == 5)
    orbit();
  else if (tab == 6)
    stressPage();
  else
    scorePage();
  for (int j = 0; j < nh; j++)
    if (focus == hits[j].id) {
      auto r = hits[j];
      RECT rect = {px(r.x - 2), px(r.y - 2), px(r.x + r.w + 2), px(r.y + r.h + 2)};
      DrawFocusRect(dc, &rect);
      break;
    }
  BitBlt(screen, 0, 0, px(W), px(H), dc, 0, 0, SRCCOPY);
  SelectObject(dc, old);
  DeleteObject(image);
  DeleteDC(dc);
  EndPaint(win, &ps);
}
static void refresh() { InvalidateRect(win, NULL, FALSE); }
static void run() {
  if (busy) {
    InterlockedExchange(&cancel, 1);
    return;
  }
  int n = 0;
  for (int i = 0; i < N; i++)
    n += enabled[groupOf(i)];
  if (!n) {
    copyText(message, L"Select a test first");
    return;
  }
  InterlockedExchange(&cancel, 0);
  completed = 0;
  passIndex = 0;
  plan.passes = extended ? 3 : 1;
  plan.blocks = extended ? 128 : 32;
  plan.seconds = extended ? 2 : 1;
  memcpy(plan.enabled, enabled, sizeof(enabled));
  total = n * plan.passes;
  record = {};
  record.config = plan;
  copyText(record.location, sys.location);
  copyText(record.device, sys.gpu);
  SYSTEMTIME t;
  GetLocalTime(&t);
  fmt(record.date, 60, L"%04d-%02d-%02d   %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour,
      t.wMinute, t.wSecond);
  busy = true;
  startTime = now();
  auto h = (HANDLE)_beginthreadex(NULL, 0, benchmark, NULL, 0, NULL);
  if (h)
    CloseHandle(h);
  else {
    busy = false;
    copyText(message, L"Unable to start");
  }
}
static void action(int id) {
  if (id < 0)
    return;
  if (id != 46)
    armed = false;
  if (id == 60 && !busy && gpuCount > 1) {
    chooseGpu((gpuIndex + 1) % gpuCount);
    hasScene = false;
    copyText(message, L"GPU changed. Run again for new measurements.");
  } else if (id >= 61 && id <= 63 && !busy)
    companion(id);
  else if (id == 50 && !busy && runs)
    setReference(history[selected]);
  else if (id == 51 && !busy)
    importReference();
  else if (id == 52 && !busy && runs) {
    compareIndex = selected;
    tab = 7;
    details = false;
    scoreNotice[0] = 0;
  } else if (id == 53)
    details = !details;
  else if (id == 46)
    startLoad();
  else if (!busy && id >= 40 && id <= 43)
    mode = id - 40;
  else if (!busy && id == 44)
    durationIndex = (durationIndex + 1) % 4;
  else if (!busy && id == 45)
    threshold = threshold >= 95 ? 70 : threshold + 5;
  else if (id == 30)
    startScene();
  else if (!busy && id >= 31 && id <= 33)
    resolution = id - 31;
  else if (id == 20 || id == 21) {
    if (id == 20 && selected)
      selected--;
    if (id == 21 && selected + 1 < runs)
      selected++;
  } else if (id < 4 || (id >= 14 && id <= 17)) {
    tab = id >= 14 ? id - 10 : id;
    if (tab == 6)
      poll();
    if (tab == 1)
      checkVolume();
  } else if (id == 4)
    run();
  else if (!busy) {
    if (id == 5)
      extended = !extended;
    if (id == 6)
      chooseFolder();
    if (id == 7 && (tab == 7   ? canScore()
                    : tab == 6 ? load.n > 0
                    : tab == 5 ? hasScene
                               : completed > 0))
      exportReport();
    if (id >= 10 && id < 14)
      enabled[id - 10] = !enabled[id - 10];
  }
  hover = -1;
  focus = -1;
  refresh();
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
  switch (m) {
  case WM_CREATE:
    win = w;
    loadHistory();
    initialReferences();
    sampleSystem();
    SetTimer(w, 1, 1000, NULL);
    return 0;
  case TEMPS:
    polling = false;
    cpuTemp = (int)a;
    gpuTemp = (int)b;
    lastReading = now();
    checkHeat();
    if (tab == 6)
      refresh();
    return 0;
  case STRESS_DONE:
    finishLoad();
    if (closing)
      DestroyWindow(w);
    else
      refresh();
    return 0;
  case WM_TIMER:
    if (tab == 6 || testing) {
      if (now() - lastReading > 4) {
        cpuTemp = gpuTemp = 0;
        checkHeat();
      }
      poll();
      if (testing)
        loadSample();
      if (tab == 6)
        refresh();
    }
    sampleSystem();
    if (tab == 3)
      refresh();
    return 0;
  case WM_PAINT:
    paint();
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_MOUSEMOVE:
  case WM_LBUTTONUP: {
    int id = hitAt((int)((short)LOWORD(b) / scale), (int)((short)HIWORD(b) / scale));
    if (m == WM_LBUTTONUP)
      action(id);
    else {
      if (hover != id) {
        hover = id;
        refresh();
      }
      SetCursor(LoadCursor(NULL, id < 0 ? IDC_ARROW : IDC_HAND));
    }
    return 0;
  }
  case WM_KEYDOWN:
    if (a == VK_TAB && nh) {
      int i = 0;
      while (i < nh && hits[i].id != focus)
        i++;
      int dir = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
      focus = hits[i == nh ? (dir > 0 ? 0 : nh - 1) : (i + nh + dir) % nh].id;
      refresh();
    }
    if ((a == VK_RETURN || a == VK_SPACE) && !(b & (1 << 30)))
      action(focus);
    if (a == VK_ESCAPE && busy)
      action(4);
    return 0;
  case STEP:
    active = (int)a;
    passIndex = (int)b;
    fmt(message, 128, L"%ls  /  %ls", groups[groupOf(active)], jobs[active]);
    refresh();
    return 0;
  case RESULT:
    record.sample[a][record.count[a]++] = *(double *)b;
    completed++;
    active = -1;
    refresh();
    return 0;
  case DONE: {
    busy = false;
    active = -1;
    record.interrupted = stopped();
    int missing = 0;
    for (int i = 0; i < N; i++)
      if (record.count[i] && !record.score(i))
        missing++;
    if (record.interrupted)
      copyText(message, L"Run stopped");
    else if (missing)
      fmt(message, 128, L"Finished  /  %d unavailable", missing);
    else
      fmt(message, 128, L"Complete in %.1f seconds", now() - startTime);
    remember();
    afterRun();
    if (closing)
      DestroyWindow(w);
    else
      refresh();
    return 0;
  }
  case SCENE_DONE:
    busy = rendering = false;
    hasScene = a;
    copyText(message, hasScene ? L"Orbit complete" : L"Orbit ended");
    if (closing)
      DestroyWindow(w);
    else
      refresh();
    return 0;
  case WM_CLOSE:
    if (busy) {
      closing = true;
      InterlockedExchange(&cancel, 1);
      return 0;
    }
    break;
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(w, m, a, b);
}
int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR, int show) {
  SetProcessDPIAware();
  CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  QueryPerformanceFrequency(&freq);
  detect();
  auto desktop = GetDC(NULL);
  scale = GetDeviceCaps(desktop, LOGPIXELSX) / 96.;
  ReleaseDC(NULL, desktop);
  RECT work;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  scale = fmin(scale, fmin((work.right - work.left - 24.) / W, (work.bottom - work.top - 62.) / H));
  WNDCLASSW wc = {};
  wc.hInstance = h;
  wc.lpszClassName = L"PulseTwo";
  wc.lpfnWndProc = proc;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
  if (!RegisterClassW(&wc))
    return 1;
  RECT r = {0, 0, px(W), px(H)};
  DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  AdjustWindowRect(&r, style, FALSE);
  HWND w = CreateWindowW(wc.lpszClassName, L"Pulse 3.2   /   PC Benchmark", style, CW_USEDEFAULT,
                         CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, h, NULL);
  if (!w)
    return 1;
  ShowWindow(w, show);
  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
  for (int i = 0; i < gpuCount; i++) {
    DROP(adapters[i]);
  }
  CoUninitialize();
  return 0;
}
