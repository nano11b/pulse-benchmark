#pragma once
#include "WorkloadMath.h"

// The suite worker exclusively owns the diagnostics until DONE. Neither a
// failed sample nor a stopped sample is replaced with an estimate.
struct BenchDiagnostics {
  wchar_t reason[12][96];
  double storageUs[4], gpuMilliseconds, matrixGflops, cacheNs[3], gpuCopyGBs;
};
static BenchDiagnostics engineDetails;

namespace workload {
struct Handle {
  HANDLE value;
  explicit Handle(HANDLE h = nullptr) : value(h) {}
  Handle(const Handle &) = delete;
  Handle &operator=(const Handle &) = delete;
  ~Handle() {
    if (value && value != INVALID_HANDLE_VALUE)
      CloseHandle(value);
  }
};

inline bool simdAvailable() {
  return IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE) != 0;
}

// Let Windows choose the core within a group, including on hybrid CPUs.
// On older Windows versions threads inherit the process' primary group.
static bool assignGroup(int worker, int count) {
  WORD groups = GetActiveProcessorGroupCount();
  if (groups < 2 || count == 1)
    return true;
  for (WORD id = 0; id < groups; ++id) {
    DWORD n = GetActiveProcessorCount(id);
    if (worker < (int)n) {
      GROUP_AFFINITY affinity = {};
      affinity.Group = id;
      affinity.Mask = n >= 64 ? ~(KAFFINITY)0 : (KAFFINITY(1) << n) - 1;
      return SetThreadGroupAffinity(GetCurrentThread(), &affinity, nullptr) != 0;
    }
    worker -= n;
  }
  return false;
}

struct Barrier {
  Handle ready{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
  Handle gate{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
  volatile LONG remaining = 0, failed = 0;
  double end = 0;
};

struct alignas(64) Runner {
  Barrier *barrier;
  int job, worker, workers;
  BYTE *a, *b;
  size_t length, offset;
  u64 units;
  double finish;
  u32 input;
  unsigned cadence;
  bool simd;
  bool batch() {
    if (job < 3) {
      u64 iters = cpuBatch(job == 2, input);
      if (job != 2 && !correctIterations(input, iters))
        return false;
      units += iters;
      return true;
    }

    size_t n = length - offset;
    if (n > 4 * MiB)
      n = 4 * MiB;
    BYTE *src = a + offset;
    if (job == 4) {
      u32 value = readLines(src, n, simd);
      input ^= value;
      if (value != uint32_t(n / 4) * 0x2a2a2a2au)
        return false;
    } else if (job == 5) {
      void *(*volatile fill)(void *, int, size_t) = memset;
      fill(src, ++input, n);
      if (src[0] != (BYTE)input || src[n - 1] != (BYTE)input)
        return false;
    } else {
      void *(*volatile cp)(void *, const void *, size_t) = memcpy;
      cp(b + offset, src, n);
      if (b[offset] != 42 || b[offset + n - 1] != 42)
        return false;
    }
    offset += n;
    if (offset == length)
      offset = 0;
    units += n;
    return true;
  }
  bool prepare() {
    if (!assignGroup(worker, workers))
      return false;
    simd = simdAvailable();
    if (job == 2) {
      volatile u32 seed = integerSeed;
      u32 x = seed;
      if (cpuBatch(true, x) != 131072 || x != integerAnswer)
        return false;
    }
    // First touch the complete partition, then prime and validate a batch.
    for (size_t pos = 0; pos < length; pos += 4 * MiB) {
      if (stopped())
        return false;
      size_t n = length - pos;
      if (n > 4 * MiB)
        n = 4 * MiB;
      memset(a + pos, 42, n);
      if (b)
        memset(b + pos, 21, n);
    }
    input = 2148437;
    double deadline = now() + .08;
    unsigned batches = 0;
    do {
      if (stopped() || !batch())
        return false;
      ++batches;
    } while (now() < deadline);
    // Target around one millisecond per clock check. Poll stop every batch.
    cadence = batches / 80;
    if (!cadence)
      cadence = 1;
    units = 0;
    offset = 0;
    input = 2148437;
    return true;
  }
};

static unsigned __stdcall participate(void *param) {
  Runner &r = *(Runner *)param;
  auto &sync = *r.barrier;
  if (!r.prepare())
    InterlockedExchange(&sync.failed, 1);
  if (!InterlockedDecrement(&sync.remaining))
    SetEvent(sync.ready.value);
  if (WaitForSingleObject(sync.gate.value, INFINITE) != WAIT_OBJECT_0 || !sync.end)
    return 0;
  do {
    for (unsigned j = 0; j < r.cadence && !stopped(); ++j) {
      if (!r.batch()) {
        InterlockedExchange(&sync.failed, 1);
        return 0;
      }
    }
    r.finish = now();
  } while (r.finish < sync.end && !stopped());
  return 0;
}

static double parallel(int job, double duration, BYTE *data = nullptr, size_t bytes = 0) {
  int count = job == 0 ? 1 : job < 3 ? plan.threads : plan.memoryThreads;
  if (count < 1 || count > 256 || (job < 3 && count > sys.workers) || (job >= 4 && count > 32))
    return 0;
  Runner tasks[256] = {};
  Handle threads[256];
  Barrier sync;
  if (!sync.gate.value || !sync.ready.value)
    return 0;
  sync.remaining = count;
  int started = 0;
  for (; started < count && !stopped(); ++started) {
    Runner &r = tasks[started];
    r.barrier = &sync;
    r.job = job;
    r.worker = started;
    r.workers = count;
    if (data) {
      size_t start = partition(bytes, started, count);
      r.a = data + start;
      r.b = job == 6 ? r.a + bytes : nullptr;
      r.length = partition(bytes, started + 1, count) - start;
    }
    threads[started].value = (HANDLE)_beginthreadex(nullptr, 0, participate, &r, 0, nullptr);
    if (!threads[started].value)
      break;
  }
  bool ready = started == count &&
               WaitForSingleObject(sync.ready.value, INFINITE) == WAIT_OBJECT_0 &&
               !InterlockedCompareExchange(&sync.failed, 0, 0) && !stopped();
  double start = now(), finish = start;
  if (ready)
    sync.end = start + duration;
  SetEvent(sync.gate.value);
  u64 units = 0;
  for (int i = 0; i < started; ++i) {
    WaitForSingleObject(threads[i].value, INFINITE);
    Runner &r = tasks[i];
    units += r.units;
    sink = r.input;
    if (!r.units)
      ready = false;
    if (r.finish > finish)
      finish = r.finish;
  }
  return ready && !sync.failed && finish > start && !stopped()
             ? units / (job < 3 ? 1.e6 : 1.e9) / (finish - start)
             : 0;
}

static double bandwidth(int job) {
  if (plan.memoryMiB < 1 || plan.memoryMiB > 4096)
    return 0;
  size_t bytes = (size_t)plan.memoryMiB * MiB, total = bytes * (job == 6 ? 2 : 1);
  MEMORYSTATUSEX stats = {};
  stats.dwLength = sizeof(stats);
  if (!GlobalMemoryStatusEx(&stats) || stats.ullAvailPhys < total + 128 * MiB)
    return 0;
  Pages pages(total);
  if (!pages.ptr)
    return 0;
  if (job != 7)
    return parallel(job, plan.seconds, pages.ptr, bytes);
  auto measure = [&](size_t length, double duration) {
    u32 *chain = (u32 *)pages.ptr;
    if (!makeCycle(chain, length, stopped))
      return 0.;
    u32 index = 0;
    u64 loads = 0;
    double start = 0, elapsed;
    do {
      for (int i = 0; i < 65536; ++i) {
        index = chain[index];
        if (index >= length / 4)
          return 0.;
      }
      sink = index;
      if (start)
        loads += 65536;
      else
        start = now();
      elapsed = now() - start;
    } while (elapsed < duration && !stopped());
    return loads && !stopped() ? elapsed * 1e9 / loads : 0.;
  };
  if (!engineDetails.cacheNs[0]) {
    for (int i = 0; i < 3 && !stopped(); ++i) {
      size_t length = 16384u << (4 * i);
      if (length > total)
        break;
      engineDetails.cacheNs[i] = measure(length, .06);
    }
  }
  return measure(bytes, plan.seconds);
}

// Use a non-inlinable call boundary and consume a rotating sample of the output.
static double matrix() {
  alignas(64) float a[elements], b[elements], out[elements];
  for (int i = 0; i < elements; ++i) {
    a[i] = float(i % 9) - 4;
    b[i] = float(i % 5) - 2;
  }
  bool simd = simdAvailable();
  auto volatile multiplyFn = &multiply;
  multiplyFn(a, b, out, simd);
  float first = 0;
  for (int i = 0; i < matrixSide; ++i)
    first += a[i] * b[i * matrixSide];
  if (first != out[0])
    return 0;
  u64 n = 0;
  double start = now(), elapsed;
  do {
    multiplyFn(a, b, out, simd);
    sink = (uint32_t)(int)out[n % elements];
    ++n;
    elapsed = now() - start;
  } while (elapsed < .1 && !stopped());
  return elapsed > 0 ? n * (2. * elements * matrixSide) / elapsed / 1.e9 : 0;
}

} // namespace workload
namespace workload {
// A missing, late or disjoint timestamp pair never invalidates an otherwise
// sound end-to-end throughput measurement.
struct GpuTimer {
  ID3D11DeviceContext *ctx;
  ID3D11Query *range = nullptr, *start = nullptr, *finish = nullptr;
  bool supported = false;
  GpuTimer(ID3D11Device *dev, ID3D11DeviceContext *context, bool enable) : ctx(context) {
    if (!enable)
      return;
    D3D11_QUERY_DESC d = {D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
    if (FAILED(ID3D11Device_CreateQuery(dev, &d, &range)))
      return;
    d.Query = D3D11_QUERY_TIMESTAMP;
    supported = SUCCEEDED(ID3D11Device_CreateQuery(dev, &d, &start)) &&
                SUCCEEDED(ID3D11Device_CreateQuery(dev, &d, &finish));
  }
  ~GpuTimer() {
    DROP(range);
    DROP(start);
    DROP(finish);
  }
  void begin() {
    if (!supported)
      return;
    ID3D11DeviceContext_Begin(ctx, (ID3D11Asynchronous *)range);
    ID3D11DeviceContext_End(ctx, (ID3D11Asynchronous *)start);
  }
  void end() {
    if (!supported)
      return;
    ID3D11DeviceContext_End(ctx, (ID3D11Asynchronous *)finish);
    ID3D11DeviceContext_End(ctx, (ID3D11Asynchronous *)range);
  }
  double seconds() {
    if (!supported)
      return 0;
    double deadline = now() + 1.;
    auto query = [&](ID3D11Query *q, void *p, UINT n) {
      while (now() < deadline && !stopped()) {
        auto hr = ID3D11DeviceContext_GetData(ctx, (ID3D11Asynchronous *)q, p, n, 0);
        if (hr != S_FALSE)
          return hr == S_OK;
        Sleep(1);
      }
      return false;
    };
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT interval = {};
    UINT64 a = 0, b = 0;
    if (!query(range, &interval, sizeof(interval)) || interval.Disjoint || !interval.Frequency ||
        !query(start, &a, sizeof(a)) || !query(finish, &b, sizeof(b)) || b <= a)
      return 0;
    return (b - a) / (double)interval.Frequency;
  }
};

// Some drivers don't count asynchronous copy-engine work in timestamp
// queries. Measure wall time through a CPU-visible readback instead.
static bool mapRead(ID3D11DeviceContext *ctx, ID3D11Buffer *stage,
                    D3D11_MAPPED_SUBRESOURCE &mapped) {
  ID3D11DeviceContext_Flush(ctx);
  double end = now() + 8;
  while (!stopped()) {
    HRESULT hr = ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)stage, 0, D3D11_MAP_READ,
                                         D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
    if (hr == S_OK)
      return true;
    if (hr != DXGI_ERROR_WAS_STILL_DRAWING || now() >= end)
      return false;
    SwitchToThread();
  }
  return false;
}

static double copyRate(ID3D11Device *dev, ID3D11DeviceContext *ctx) {
  constexpr UINT bytes = 32 * MiB;
  Pages source(bytes);
  if (!source.ptr)
    return 0;
  auto *words = (u32 *)source.ptr;
  for (UINT i = 0; i < bytes / 4; ++i)
    words[i] = i * 2654435761u;
  ID3D11Buffer *x = nullptr, *y = nullptr, *stage = nullptr;
  D3D11_BUFFER_DESC d = {bytes, D3D11_USAGE_DEFAULT, 0, 0, 0, 0};
  D3D11_BUFFER_DESC sd = {16, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0};
  D3D11_SUBRESOURCE_DATA initial = {source.ptr, 0, 0};
  auto check = [&](ID3D11Buffer *from, UINT offset) {
    D3D11_BOX box = {offset, 0, 0, offset + 16, 1, 1};
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)stage, 0, 0, 0, 0,
                                              (ID3D11Resource *)from, 0, &box);
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (!mapRead(ctx, stage, mapped))
      return false;
    bool valid = !memcmp(mapped.pData, source.ptr + offset, 16);
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)stage, 0);
    return valid;
  };
  double seconds = 0;
  if (SUCCEEDED(ID3D11Device_CreateBuffer(dev, &d, &initial, &x)) &&
      SUCCEEDED(ID3D11Device_CreateBuffer(dev, &d, nullptr, &y)) &&
      SUCCEEDED(ID3D11Device_CreateBuffer(dev, &sd, nullptr, &stage))) {
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)y, (ID3D11Resource *)x);
    if (check(y, 0) && !stopped()) {
      double begin = now();
      for (int i = 0; i < 4; ++i) {
        ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)x, (ID3D11Resource *)y);
        ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)y, (ID3D11Resource *)x);
      }
      if (check(y, bytes - 16))
        seconds = now() - begin;
    }
  }
  DROP(stage);
  DROP(x);
  DROP(y);
  return seconds > 0 ? 8. * bytes / 1e9 / seconds : 0;
}
static bool validVector(const void *data) {
  const float *p = (const float *)data;
  for (int i = 0; i < 4; ++i)
    if (!(p[i] >= 0 && p[i] < 1))
      return false;
  return p[0] + p[1] + p[2] + p[3] > 0;
}
} // namespace workload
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
    workload::GpuTimer timer(dev, ctx, !verify);
    double start = 0, elapsed = 0;
    int n = 0;
    do {
      if (stopped() || (verify && !beforeEnd()))
        return;
      double began = now();
      bool measure = start && n == 0 && !verify;
      if (measure)
        timer.begin();
      for (int i = 0; i < (verify ? 1 : 8); ++i)
        ID3D11DeviceContext_Dispatch(ctx, 1024, 1, 1);
      if (measure)
        timer.end();
      UINT base = ((u32)n * 1031u % 262144u) * 16;
      D3D11_BOX box = {base, 0, 0, base + 16, 1, 1};
      ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)stage, 0, 0, 0, 0,
                                                (ID3D11Resource *)buf, 0, &box);
      D3D11_MAPPED_SUBRESOURCE mapped;
      if (!workload::mapRead(ctx, stage, mapped))
        return;
      bool correct =
          verify ? verifyGpu(mapped.pData, base / 4) : workload::validVector(mapped.pData);
      ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)stage, 0);
      if (!correct) {
        if (verify)
          halt(3);
        return;
      }
      if (verify) {
        InterlockedIncrement(batches + 2);
        throttle(began);
      }
      if (!start)
        start = now();
      else {
        ++n;
        elapsed = now() - start;
      }
    } while (verify ? beforeEnd() : (elapsed < duration && !stopped()));
    if (verify) {
      result = 1;
      return;
    }
    if (elapsed > 0 && !stopped()) {
      result = n * 8. * 262144 / 1.e6 / elapsed;
      engineDetails.gpuMilliseconds = timer.seconds() * 1000 / 8;
      if (plan.profile != 4 && !engineDetails.gpuCopyGBs)
        engineDetails.gpuCopyGBs = workload::copyRate(dev, ctx);
    }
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

namespace workload {
struct TempFile {
  Handle file;
  Pages pages{blockSize};
  u32 seed = 19;
  const wchar_t *reason = L"Drive unavailable or temporary file could not be created";
  bool prepared = false;

  bool open() {
    wchar_t volume[MAX_PATH] = {};
    ULARGE_INTEGER freeBytes = {};
    DWORD sector = 0, cluster = 0, freeClusters = 0, totalClusters = 0;
    size_t len = wcslen(sys.location);
    if (!len || len > MAX_PATH - 48 || !pages.ptr ||
        !GetVolumePathNameW(sys.location, volume, MAX_PATH) ||
        GetDriveTypeW(volume) == DRIVE_REMOTE ||
        !GetDiskFreeSpaceW(volume, &cluster, &sector, &freeClusters, &totalClusters) ||
        !GetDiskFreeSpaceExW(sys.location, &freeBytes, nullptr, nullptr))
      return false;
    if (!canCreate(plan.blocks, freeBytes.QuadPart, sector, plan.queueDepth)) {
      reason = L"Insufficient free space, unsupported sector size or invalid I/O settings";
      return false;
    }
    wchar_t path[MAX_PATH];
    fmt(path, MAX_PATH, L"%ls%lspulse-%lu-%llu.tmp", sys.location,
        sys.location[len - 1] == L'\\' ? L"" : L"\\", GetCurrentProcessId(), GetTickCount64());
    file.value = CreateFileW(path, GENERIC_WRITE | GENERIC_READ | DELETE, 0, nullptr, CREATE_NEW,
                             FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_NO_BUFFERING |
                                 FILE_FLAG_WRITE_THROUGH | FILE_FLAG_OVERLAPPED,
                             nullptr);
    if (file.value == INVALID_HANDLE_VALUE)
      return false;
    u32 dataSeed = 19;
    for (int i = 0; i < MiB; ++i)
      ((u32 *)pages.ptr)[i] = random32(dataSeed);
    reason = L"Temporary I/O failed, timed out or returned invalid data";
    return true;
  }

  double test(int job, bool verifyLast = false) {
    bool random = job >= 10, reading = job % 2 == 0 || verifyLast;
    DWORD size = random ? pageSize : (DWORD)blockSize;
    int count = verifyLast ? 1 : random ? plan.blocks * 4 : plan.blocks;
    int depth = random && !verifyLast ? plan.queueDepth : 1;
    if (depth > count)
      depth = count;
    struct Request {
      Handle event;
      OVERLAPPED io = {};
      BYTE *data = nullptr;
      u32 page = 0;
      double began = 0;
      bool pending = false;
    } requests[32];
    for (int i = 0; i < depth; ++i) {
      requests[i].event.value = CreateEventW(nullptr, TRUE, FALSE, nullptr);
      if (!requests[i].event.value)
        return 0;
      requests[i].data = pages.ptr + i * size;
    }
    // CancelIoEx alone does not guarantee completion. Drain before any request
    // buffer, event or OVERLAPPED object is destroyed, also on error paths.
    struct Drain {
      HANDLE file;
      Request *requests;
      int depth;
      ~Drain() {
        for (int j = 0; j < depth; ++j) {
          Request &r = requests[j];
          if (!r.pending)
            continue;
          CancelIoEx(file, &r.io);
          DWORD n;
          GetOverlappedResult(file, &r.io, &n, TRUE);
        }
      }
    } drain{file.value, requests, depth};

    int issued = 0, completed = 0;
    double latency = 0;
    auto submit = [&](Request &r) {
      if (stopped())
        return false;
      r.page = random ? (verifyLast ? seed : random32(seed)) % (plan.blocks * 1024) : issued * 1024;
      ++issued;
      r.io = {};
      r.io.hEvent = r.event.value;
      ResetEvent(r.io.hEvent);
      r.io.Offset = r.page * pageSize;
      for (DWORD i = 0; i < size / pageSize; ++i)
        stamp((u32 *)(r.data + i * pageSize), r.page + i, reading ? !verifyLast : random);
      r.began = now();
      BOOL ok = reading ? ReadFile(file.value, r.data, size, nullptr, &r.io)
                        : WriteFile(file.value, r.data, size, nullptr, &r.io);
      r.pending = ok || GetLastError() == ERROR_IO_PENDING;
      return r.pending;
    };
    double start = now();
    for (int i = 0; i < depth; ++i)
      if (!submit(requests[i]))
        return 0;
    int next = 0;
    while (completed < count) {
      HANDLE handles[32];
      int index[32], n = 0;
      for (int j = 0; j < depth; ++j) {
        int i = (j + next) % depth;
        if (!requests[i].pending)
          continue;
        if (now() - requests[i].began > 30)
          return 0;
        handles[n] = requests[i].event.value;
        index[n++] = i;
      }
      if (!n || stopped())
        return 0;
      DWORD done = WaitForMultipleObjects(n, handles, FALSE, 20);
      if (done == WAIT_TIMEOUT)
        continue;
      if (done >= (DWORD)n)
        return 0;
      next = (index[done] + 1) % depth;
      Request &r = requests[index[done]];
      DWORD bytes = 0;
      if (!GetOverlappedResult(file.value, &r.io, &bytes, FALSE))
        return 0;
      r.pending = false;
      latency += now() - r.began;
      if (bytes != size)
        return 0;
      if (reading) {
        for (DWORD i = 0; i < size / pageSize; ++i)
          if (!intact((u32 *)(r.data + i * pageSize), r.page + i, verifyLast))
            return 0;
      }
      ++completed;
      if (issued < count && !submit(r))
        return 0;
    }
    if (!reading && !FlushFileBuffers(file.value))
      return 0;
    double dt = now() - start;
    if (dt <= 0 || stopped())
      return 0;
    if (!verifyLast && selected(plan, job))
      engineDetails.storageUs[job - 8] = latency * 1.e6 / count;
    return (random ? count : (double)count * size / 1e6) / dt;
  }

  double measure(int job) {
    if (!file.value && open()) {
      double write = test(9); // seed read-only and random-only selections
      prepared = write > 0;
      if (job == 9)
        return write;
    }
    if (!prepared)
      return 0;
    double value = test(job);
    if (job == 11 && value && !test(job, true))
      value = 0;
    return value;
  }
};
} // namespace workload

using BenchNotify = void (*)(UINT, WPARAM, LPARAM);
static void runSuite(BenchNotify notify) {
  engineDetails = {};
  for (int pass = 0; pass < plan.passes && !stopped(); ++pass) {
    workload::TempFile disk;
    int order[] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 8, 10, 11};
    for (int i : order) {
      if (stopped())
        break;
      if (!selected(plan, i))
        continue;
      notify(STEP, i, pass);
      if (stopped())
        break;
      double value = 0;
      if (i < 3) {
        value = workload::parallel(i, plan.seconds);
        if (i == 0 && !pass && value && !stopped() && plan.profile != 4)
          engineDetails.matrixGflops = workload::matrix();
      } else if (i == 3)
        value = gpu(plan.seconds);
      else if (i < 8)
        value = plan.profile == 4 ? memory(i, plan.seconds) : workload::bandwidth(i);
      else
        value = disk.measure(i);
      if (stopped())
        break;
      if (!isfinite(value) || value <= 0) {
        value = 0;
        copyText(engineDetails.reason[i],
                 i < 3    ? L"Worker startup or CPU validation failed"
                 : i == 3 ? L"Direct3D 11 compute unavailable, timed out or returned invalid data"
                 : i < 8  ? L"Insufficient available memory, worker or data validation failure"
                          : disk.reason);
      }
      notify(RESULT, i, (LPARAM)&value);
    }
  }
  notify(DONE, 0, 0);
}
static unsigned __stdcall benchmark(void *) {
  runSuite([](UINT message, WPARAM arg, LPARAM data) {
    if (message == DONE)
      PostMessage(win, message, arg, data);
    else
      SendMessage(win, message, arg, data);
  });
  return 0;
}
