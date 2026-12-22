#define UNICODE
#define _UNICODE
#include <windows.h>
#include <wbemidl.h>
#include "src/hardware/SensorTypes.h"

// WMI is optional and entirely off the UI and benchmark threads. Reject partial
// result sets so a stalled provider can't hide the loss of its hottest sensor.
namespace {
struct Text {
  BSTR value;
  explicit Text(const wchar_t *s) : value(SysAllocString(s)) {}
  ~Text() { SysFreeString(value); }
};
struct Field {
  VARIANT v = {};
  Field(IWbemClassObject *obj, const wchar_t *name) { obj->Get(name, 0, &v, nullptr, nullptr); }
  const wchar_t *lower() { return v.vt == VT_BSTR && v.bstrVal ? _wcslwr(v.bstrVal) : L""; }
  double number() const {
    if (v.vt == VT_R4)
      return v.fltVal;
    if (v.vt == VT_R8)
      return v.dblVal;
    if (v.vt == VT_I4)
      return v.lVal;
    return -1;
  }
  ~Field() { VariantClear(&v); }
};

bool collect(IEnumWbemClassObject *rows, telemetry::Sensors &snapshot) {
  const ULONGLONG deadline = GetTickCount64() + 2000;
  for (int j = 0; j < 4096 && GetTickCount64() < deadline; ++j) {
    IWbemClassObject *obj = nullptr;
    ULONG count = 0;
    HRESULT result = rows->Next(700, 1, &obj, &count);
    if (result != WBEM_S_NO_ERROR || !count || !obj) {
      if (obj)
        obj->Release();
      return result == WBEM_S_FALSE && !count;
    }
    Field id(obj, L"Identifier"), kind(obj, L"SensorType"), name(obj, L"Name"),
        value(obj, L"Value");
    obj->Release();
    const wchar_t *identifier = id.lower(), *type = kind.lower();
    if (!*identifier || !*type)
      return false;
    snapshot.add(identifier, type, name.lower(), value.number());
  }
  return false;
}
} // namespace

bool readSensors(telemetry::Sensors &snapshot) {
  if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)))
    return false;
  IWbemLocator *loc = nullptr;
  IWbemServices *svc = nullptr;
  IEnumWbemClassObject *rows = nullptr;
  Text path(L"ROOT\\LibreHardwareMonitor"), language(L"WQL"),
      query(L"SELECT Identifier,SensorType,Name,Value FROM Sensor");
  bool ok = path.value && language.value && query.value &&
            SUCCEEDED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_IWbemLocator, (void **)&loc)) &&
            SUCCEEDED(loc->ConnectServer(path.value, nullptr, nullptr, nullptr,
                                         WBEM_FLAG_CONNECT_USE_MAX_WAIT, nullptr, nullptr, &svc)) &&
            SUCCEEDED(CoSetProxyBlanket(svc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                                        RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE,
                                        nullptr, EOAC_NONE)) &&
            SUCCEEDED(svc->ExecQuery(language.value, query.value,
                                     WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr,
                                     &rows)) &&
            collect(rows, snapshot);
  if (rows)
    rows->Release();
  if (svc)
    svc->Release();
  if (loc)
    loc->Release();
  CoUninitialize();
  return ok;
}
