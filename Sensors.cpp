#define UNICODE
#define _UNICODE
#include <windows.h>
#include <wbemidl.h>
#include <math.h>

// All WMI calls stay off both the window thread and the workload controller.
// Use only CPU/GPU temperature readings, never ACPI chassis thermal zones.
struct Text {
  BSTR value;
  Text(const wchar_t *s) : value(SysAllocString(s)) {}
  ~Text() { SysFreeString(value); }
};
extern "C" void readTemperatures(int *cpu, int *gpu) {
  *cpu = *gpu = 0;
  if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)))
    return;
  IWbemLocator *loc = nullptr;
  IWbemServices *svc = nullptr;
  IEnumWbemClassObject *rows = nullptr;
  Text path(L"ROOT\\LibreHardwareMonitor"), language(L"WQL"),
      query(L"SELECT Identifier,Value FROM Sensor WHERE SensorType='Temperature'");
  if (SUCCEEDED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator,
                                 (void **)&loc)) &&
      SUCCEEDED(loc->ConnectServer(path.value, nullptr, nullptr, nullptr,
                                   WBEM_FLAG_CONNECT_USE_MAX_WAIT, nullptr, nullptr, &svc)) &&
      SUCCEEDED(CoSetProxyBlanket(svc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                                  RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr,
                                  EOAC_NONE)) &&
      SUCCEEDED(svc->ExecQuery(language.value, query.value,
                               WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr,
                               &rows))) {
    for (int j = 0; j < 300; j++) {
      IWbemClassObject *obj = nullptr;
      ULONG count = 0;
      if (FAILED(rows->Next(700, 1, &obj, &count)) || !count)
        break;
      VARIANT id = {}, value = {}, num = {};
      if (SUCCEEDED(obj->Get(L"Identifier", 0, &id, nullptr, nullptr)) && id.vt == VT_BSTR &&
          id.bstrVal && SUCCEEDED(obj->Get(L"Value", 0, &value, nullptr, nullptr)) &&
          value.vt != VT_NULL && SUCCEEDED(VariantChangeType(&num, &value, 0, VT_R8)) &&
          num.dblVal > 0 && num.dblVal < 200) {
        _wcslwr(id.bstrVal);
        int temp = (int)ceil(num.dblVal);
        if (wcsstr(id.bstrVal, L"cpu/") && temp > *cpu)
          *cpu = temp;
        if (wcsstr(id.bstrVal, L"gpu") && temp > *gpu)
          *gpu = temp;
      }
      VariantClear(&id);
      VariantClear(&value);
      VariantClear(&num);
      obj->Release();
    }
  }
  if (rows)
    rows->Release();
  if (svc)
    svc->Release();
  if (loc)
    loc->Release();
  CoUninitialize();
}
