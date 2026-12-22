#pragma once
#include <winioctl.h>
#include "Firmware.h"
#include "SensorTypes.h"
struct Machine {
  wchar_t processor[160], motherboard[160], bios[120], capacity[120], cores[120], gpu[160],
      location[MAX_PATH], volume[160], architecture[64], clock[80], cache[128], instructions[128],
      hybrid[120], gpuDriver[120], gpuMemory[120], directX[120], ramConfig[120], drive[180],
      os[160], power[128], battery[80], volumeDevice[MAX_PATH];
  wchar_t diskLetter;
  int workers, physical, logical, groups;
  ULONGLONG freeBytes;
  IDXGIAdapter1 *adapter;
} sys;
static IDXGIAdapter1 *adapters[32];
static int gpuCount, gpuIndex;
static wchar_t adapterNames[32][160];
static void registry(const wchar_t *key, const wchar_t *name, wchar_t *dst, DWORD bytes) {
  if (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, NULL, dst, &bytes) !=
          ERROR_SUCCESS ||
      !*dst)
    wcscpy(dst, L"Unavailable");
}
static void checkVolume() {
  wchar_t root[MAX_PATH] = {}, fs[40] = {};
  ULARGE_INTEGER freeBytes = {}, total = {};
  sys.freeBytes = 0;
  sys.diskLetter = 0;
  sys.volumeDevice[0] = 0;
  copyText(sys.drive, L"Model and interface unavailable");
  copyText(sys.volume, L"Choose a writable folder");
  if (!sys.location[0] || !GetVolumePathNameW(sys.location, root, MAX_PATH) ||
      GetDriveTypeW(root) == DRIVE_REMOTE ||
      !GetDiskFreeSpaceExW(sys.location, &freeBytes, &total, NULL))
    return;
  GetVolumeInformationW(root, NULL, 0, NULL, NULL, NULL, fs, 40);
  sys.freeBytes = freeBytes.QuadPart;
  if (wcslen(root) == 3 && root[1] == 58)
    sys.diskLetter = root[0];
  fmt(sys.volume, 160, L"%ls  %ls   ·   %.1f GiB free of %.1f GiB", root, fs,
      freeBytes.QuadPart / (1024. * MiB), total.QuadPart / (1024. * MiB));
  if (!GetVolumeNameForVolumeMountPointW(root, sys.volumeDevice, MAX_PATH))
    return;
  size_t n = wcslen(sys.volumeDevice);
  if (n && sys.volumeDevice[n - 1] == L'\\')
    sys.volumeDevice[n - 1] = 0;
  // No read/write access requested. These metadata queries can be denied on
  // multi-disk volumes, virtual disks or storage drivers without pass-through.
  HANDLE disk = CreateFileW(sys.volumeDevice, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_EXISTING, 0, NULL);
  if (disk == INVALID_HANDLE_VALUE)
    return;
  STORAGE_PROPERTY_QUERY query = {};
  query.PropertyId = StorageDeviceProperty;
  alignas(STORAGE_DEVICE_DESCRIPTOR) BYTE data[2048] = {};
  DWORD bytes = 0;
  if (DeviceIoControl(disk, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), data, sizeof(data),
                      &bytes, NULL) &&
      bytes >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
    auto *dev = (STORAGE_DEVICE_DESCRIPTOR *)data;
    auto off = dev->ProductIdOffset;
    wchar_t model[96] = L"Model unavailable";
    if (off && off < bytes && data[off] && memchr(data + off, 0, bytes - off))
      MultiByteToWideChar(CP_ACP, 0, (char *)data + off, -1, model, 96);
    const wchar_t *bus = dev->BusType == BusTypeNvme   ? L"NVMe"
                         : dev->BusType == BusTypeSata ? L"SATA"
                         : dev->BusType == BusTypeUsb  ? L"USB"
                         : dev->BusType == BusTypeScsi ? L"SCSI"
                         : dev->BusType == BusTypeSas  ? L"SAS"
                         : dev->BusType == BusTypeRAID ? L"RAID"
                                                       : L"Bus unavailable";
    query.PropertyId = StorageDeviceSeekPenaltyProperty;
    DEVICE_SEEK_PENALTY_DESCRIPTOR seek = {};
    const wchar_t *type = L"";
    if (DeviceIoControl(disk, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), &seek,
                        sizeof(seek), &bytes, NULL) &&
        bytes >= sizeof(seek))
      type = seek.IncursSeekPenalty ? L"  ·  Seek penalty" : L"  ·  No seek penalty";
    fmt(sys.drive, 180, L"%ls  ·  %ls%ls", model, bus, type);
  }
  CloseHandle(disk);
}

// Display-class subkeys can outlive the device. Only accept this boot's exact
// LUID, never infer a driver from a product name shared by several adapters.
static bool displayDriver(const LUID &id) {
  if (!(id.HighPart || id.LowPart))
    return false;
  HKEY display;
  if (RegOpenKeyExW(
          HKEY_LOCAL_MACHINE,
          L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}", 0,
          KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE, &display) != ERROR_SUCCESS)
    return false;
  bool found = false;
  for (DWORD j = 0; j < 256 && !found; ++j) {
    wchar_t name[64], driver[120] = {};
    DWORD count = 64;
    LSTATUS result = RegEnumKeyExW(display, j, name, &count, NULL, NULL, NULL, NULL);
    if (result == ERROR_NO_MORE_ITEMS)
      break;
    if (result != ERROR_SUCCESS)
      continue;
    LUID candidate = {};
    DWORD size = sizeof(candidate);
    if (RegGetValueW(display, name, L"AdapterLuid", RRF_RT_REG_BINARY | RRF_RT_REG_QWORD, nullptr,
                     &candidate, &size) ||
        size != sizeof(candidate) || memcmp(&id, &candidate, sizeof(id)))
      continue;
    size = sizeof(driver);
    if (!RegGetValueW(display, name, L"DriverVersion", RRF_RT_REG_SZ, nullptr, driver, &size) &&
        *driver) {
      copyText(sys.gpuDriver, driver);
      found = true;
    }
  }
  RegCloseKey(display);
  return found;
}
static void chooseGpu(int index) {
  DXGI_ADAPTER_DESC1 desc = {};
  if (index < 0 || index >= gpuCount || FAILED(IDXGIAdapter1_GetDesc1(adapters[index], &desc)))
    return;
  gpuIndex = index;
  sys.adapter = adapters[index];
  copyText(sys.gpu, desc.Description);
  fmt(sys.gpuMemory, 120, L"%.1f GiB dedicated  ·  %.1f GiB shared",
      desc.DedicatedVideoMemory / (1024. * MiB), desc.SharedSystemMemory / (1024. * MiB));
  LARGE_INTEGER version = {};
  copyText(sys.gpuDriver, L"Driver version unavailable");
  if (!displayDriver(desc.AdapterLuid) &&
      SUCCEEDED(IDXGIAdapter1_CheckInterfaceSupport(sys.adapter, IID_IDXGIDevice, &version)) &&
      version.QuadPart)
    fmt(sys.gpuDriver, 120, L"UMD %u.%u.%u.%u", HIWORD(version.HighPart), LOWORD(version.HighPart),
        HIWORD(version.LowPart), LOWORD(version.LowPart));
  D3D_FEATURE_LEVEL level = {};
  HRESULT hr = D3D11CreateDevice((IDXGIAdapter *)sys.adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL, 0,
                                 NULL, 0, D3D11_SDK_VERSION, NULL, &level, NULL);
  wchar_t feature[40] = L"D3D11 unavailable";
  if (SUCCEEDED(hr))
    fmt(feature, 40, L"D3D11  FL %u.%u", unsigned(level) >> 12, (unsigned(level) >> 8) & 15);
  HMODULE d12 = LoadLibraryExW(L"d3d12.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  bool supports12 = false;
  if (d12) {
    using Create = HRESULT(WINAPI *)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);
    auto create = (Create)GetProcAddress(d12, "D3D12CreateDevice");
    const GUID device = {
        0x189819f1, 0x1db6, 0x4b57, {0xbe, 0x54, 0x18, 0x21, 0x33, 0x9b, 0x85, 0xf7}};
    supports12 =
        create && SUCCEEDED(create((IUnknown *)sys.adapter, D3D_FEATURE_LEVEL_11_0, device, NULL));
    FreeLibrary(d12);
  }
  fmt(sys.directX, 120, L"%ls   ·   %ls", feature,
      supports12 ? L"D3D12 capable" : L"D3D12 unavailable");
}
static void powerStatus() {
  SYSTEM_POWER_STATUS state = {};
  copyText(sys.battery, L"Power source unavailable");
  if (GetSystemPowerStatus(&state)) {
    const wchar_t *ac = state.ACLineStatus == 1   ? L"AC power"
                        : state.ACLineStatus == 0 ? L"On battery"
                                                  : L"Source unknown";
    if (state.BatteryLifePercent <= 100 && !(state.BatteryFlag & 128))
      fmt(sys.battery, 80, L"%ls  ·  %d%% remaining", ac, state.BatteryLifePercent);
    else
      copyText(sys.battery, ac);
  }
  copyText(sys.power, L"Plan unavailable");
  HMODULE dll = LoadLibraryExW(L"powrprof.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!dll)
    return;
  using Active = DWORD(WINAPI *)(HKEY, GUID **);
  using Name = DWORD(WINAPI *)(HKEY, const GUID *, const GUID *, const GUID *, PUCHAR, LPDWORD);
  auto active = (Active)GetProcAddress(dll, "PowerGetActiveScheme");
  auto friendly = (Name)GetProcAddress(dll, "PowerReadFriendlyName");
  GUID *scheme = nullptr;
  if (active && friendly && !active(NULL, &scheme) && scheme) {
    DWORD len = sizeof(sys.power);
    if (friendly(NULL, scheme, NULL, NULL, (PUCHAR)sys.power, &len) || !*sys.power)
      copyText(sys.power, L"Plan unavailable");
    LocalFree(scheme);
  }
  FreeLibrary(dll);
}
static void detect() {
  const wchar_t *cpuKey = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
  registry(cpuKey, L"ProcessorNameString", sys.processor, sizeof(sys.processor));
  DWORD mhz = 0, size = sizeof(mhz);
  if (!RegGetValueW(HKEY_LOCAL_MACHINE, cpuKey, L"~MHz", RRF_RT_REG_DWORD, NULL, &mhz, &size) &&
      mhz)
    fmt(sys.clock, 80, L"%lu MHz (registry)", mhz);
  else
    copyText(sys.clock, L"Clock unavailable");
  const wchar_t *key = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
  wchar_t maker[96], board[96];
  registry(key, L"BaseBoardManufacturer", maker, sizeof(maker));
  registry(key, L"BaseBoardProduct", board, sizeof(board));
  fmt(sys.motherboard, 160, L"%ls  %ls", !wcscmp(maker, L"Unavailable") ? L"" : maker, board);
  registry(key, L"BIOSVersion", sys.bios, sizeof(sys.bios));
  SYSTEM_INFO info = {};
  GetNativeSystemInfo(&info);
  copyText(sys.architecture, info.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ? L"x86-64"
                             : info.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64
                                 ? L"ARM64  ·  x64 emulation"
                                 : L"Unknown architecture");
  copyText(sys.instructions, L"SSE2");
  const struct {
    DWORD id;
    const wchar_t *name;
  } features[] = {{PF_SSE3_INSTRUCTIONS_AVAILABLE, L"  SSE3"},
                  {PF_SSE4_1_INSTRUCTIONS_AVAILABLE, L"  SSE4.1"},
                  {PF_SSE4_2_INSTRUCTIONS_AVAILABLE, L"  SSE4.2"},
                  {PF_AVX_INSTRUCTIONS_AVAILABLE, L"  AVX"},
                  {PF_AVX2_INSTRUCTIONS_AVAILABLE, L"  AVX2"},
                  {PF_AVX512F_INSTRUCTIONS_AVAILABLE, L"  AVX512F"}};
  for (const auto &f : features)
    if (IsProcessorFeaturePresent(f.id))
      wcscat(sys.instructions, f.name);
  sys.logical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
  sys.groups = GetActiveProcessorGroupCount();
  sys.workers = sys.logical > telemetry::maxThreads ? telemetry::maxThreads
                : sys.logical                       ? sys.logical
                                                    : 1;
  size = 0;
  GetLogicalProcessorInformationEx(RelationAll, NULL, &size);
  auto *raw = (BYTE *)malloc(size);
  int classes[256] = {}, cache[4] = {};
  if (raw && GetLogicalProcessorInformationEx(
                 RelationAll, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)raw, &size)) {
    for (DWORD off = 0; off < size;) {
      auto *p = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(raw + off);
      if (!p->Size || p->Size > size - off)
        break;
      if (p->Relationship == RelationProcessorCore) {
        ++sys.physical;
        ++classes[p->Processor.EfficiencyClass];
      }
      if (p->Relationship == RelationCache && p->Cache.Level <= 3)
        cache[p->Cache.Level] += p->Cache.CacheSize / 1024;
      off += p->Size;
    }
  }
  free(raw);
  if (sys.physical)
    fmt(sys.cores, 120, L"%d cores  ·  %d logical processors", sys.physical, sys.logical);
  else
    fmt(sys.cores, 120, L"%d logical processors", sys.logical);
  int highest = 255;
  while (highest && !classes[highest])
    --highest;
  if (classes[highest] && classes[highest] < sys.physical)
    fmt(sys.hybrid, 120, L"%d higher performance  ·  %d lower class", classes[highest],
        sys.physical - classes[highest]);
  else
    copyText(sys.hybrid, L"No hybrid split reported");
  wchar_t cacheText[4][24] = {};
  for (int j = 1; j <= 3; ++j) {
    if (cache[j])
      fmt(cacheText[j], 24, L"%d KiB", cache[j]);
    else
      copyText(cacheText[j], L"—");
  }
  fmt(sys.cache, 128, L"L1 %ls   L2 %ls   L3 %ls", cacheText[1], cacheText[2], cacheText[3]);
  MEMORYSTATUSEX mem = {};
  mem.dwLength = sizeof(mem);
  ULONGLONG installed = 0;
  copyText(sys.capacity, L"Capacity unavailable");
  if (GlobalMemoryStatusEx(&mem)) {
    if (GetPhysicallyInstalledSystemMemory(&installed) && installed)
      fmt(sys.capacity, 120, L"%.1f GiB installed  ·  %.1f GiB usable", installed / double(MiB),
          mem.ullTotalPhys / (1024. * MiB));
    else
      fmt(sys.capacity, 120, L"%.1f GiB usable", mem.ullTotalPhys / (1024. * MiB));
  }
  copyText(sys.ramConfig, L"Configuration unavailable");
  UINT bytes = GetSystemFirmwareTable('RSMB', 0, NULL, 0);
  if (bytes && bytes < 16 * MiB) {
    BYTE *data = (BYTE *)malloc(bytes);
    telemetry::MemoryModules m;
    if (data && GetSystemFirmwareTable('RSMB', 0, data, bytes) == bytes && m.read(data, bytes)) {
      if (m.incomplete)
        fmt(sys.ramConfig, 120, L"%u populated  ·  Speed unavailable", m.count);
      else if (m.slow == m.fast)
        fmt(sys.ramConfig, 120, L"%u populated  ·  %u MT/s", m.count, m.fast);
      else
        fmt(sys.ramConfig, 120, L"%u populated  ·  %u–%u MT/s", m.count, m.slow, m.fast);
    }
    free(data);
  }
  OSVERSIONINFOEXW os = {};
  os.dwOSVersionInfoSize = sizeof(os);
  using Version = LONG(WINAPI *)(OSVERSIONINFOW *);
  auto version = (Version)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
  if (version && !version((OSVERSIONINFOW *)&os)) {
    if (os.wProductType == VER_NT_WORKSTATION && os.dwMajorVersion == 10)
      fmt(sys.os, 160, L"Windows %d  ·  Build %lu", os.dwBuildNumber >= 22000 ? 11 : 10,
          os.dwBuildNumber);
    else
      fmt(sys.os, 160, L"Windows %lu.%lu  ·  Build %lu", os.dwMajorVersion, os.dwMinorVersion,
          os.dwBuildNumber);
  } else
    copyText(sys.os, L"Windows build unavailable");
  powerStatus();
  copyText(sys.gpu, L"No hardware adapter detected");
  copyText(sys.gpuMemory, L"Unavailable");
  copyText(sys.gpuDriver, L"Unavailable");
  copyText(sys.directX, L"Unavailable");
  IDXGIFactory1 *factory = nullptr;
  if (SUCCEEDED(CreateDXGIFactory1(IID_IDXGIFactory1, (void **)&factory))) {
    for (UINT i = 0; gpuCount < 32; ++i) {
      IDXGIAdapter1 *a = nullptr;
      if (FAILED(IDXGIFactory1_EnumAdapters1(factory, i, &a)))
        break;
      DXGI_ADAPTER_DESC1 desc = {};
      if (SUCCEEDED(IDXGIAdapter1_GetDesc1(a, &desc)) &&
          !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
        copyText(adapterNames[gpuCount], desc.Description);
        adapters[gpuCount++] = a;
      } else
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
