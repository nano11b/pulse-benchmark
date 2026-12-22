#pragma once
#include "../storage/Library.h"
#include "Suite.h"
#include "Cards.h"
#include <fcntl.h>
#include <io.h>

namespace PulseReport {
static const wchar_t *errorText = L"";
static bool fail(const wchar_t *message) {
  errorText = message;
  return false;
}
} // namespace PulseReport
static const wchar_t *reportError() { return PulseReport::errorText; }
static bool printJSON(FILE *out, const Entry &e, bool anonymous) {
  using namespace PulseReport;
  errorText = L"";
  if (!out || !library::valid(e))
    return fail(L"No valid suite measurements.");
  Entry copy = e;
  if (anonymous)
    anonymize(copy);
  return (writeJSON(out, copy) && !fflush(out)) || fail(L"Could not write JSON.");
}
static bool exportEntry(const wchar_t *path, const Entry &e, int format, bool anonymous,
                        bool replace = true) {
  using namespace PulseReport;
  errorText = L"";
  if (!library::valid(e))
    return fail(L"No valid suite measurements.");
  if (format < 0 || format > 3)
    return fail(L"Unsupported report format.");
  wchar_t temp[MAX_PATH], dest[MAX_PATH], folder[MAX_PATH], *leaf = nullptr;
  DWORD n = path && *path ? GetFullPathNameW(path, MAX_PATH, dest, &leaf) : 0;
  if (!n || n >= MAX_PATH || !leaf || !*leaf)
    return fail(L"Choose a shorter file name.");
  wcscpy(folder, dest);
  folder[leaf - dest] = 0;
  // Never reopen a predictable temporary name or truncate an existing file.
  HANDLE h = INVALID_HANDLE_VALUE;
  for (unsigned attempt = 0; attempt < 8; attempt++) {
    if (_snwprintf_s(temp, MAX_PATH, _TRUNCATE, L"%lspulse-%08lx-%08lx.tmp", folder,
                     GetCurrentProcessId(), GetTickCount() + attempt) < 0)
      return fail(L"Choose a shorter output folder.");
    if (!_wcsicmp(temp, dest))
      continue;
    h = CreateFileW(temp, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS)
      break;
  }
  if (h == INVALID_HANDLE_VALUE)
    return fail(L"Cannot create a temporary file in this folder.");
  int fd = _open_osfhandle((intptr_t)h, _O_WRONLY | _O_BINARY);
  FILE *f = fd < 0 ? nullptr : _fdopen(fd, "wb");
  if (fd < 0)
    CloseHandle(h);
  else if (!f)
    _close(fd);
  Entry copy = e;
  if (anonymous)
    anonymize(copy);
  bool ok = false;
  if (f) {
    ok = format == 0   ? writeCSV(f, copy)
         : format == 1 ? writeJSON(f, copy)
         : format == 2 ? html(f, copy)
                       : png(f, copy);
    ok = ok && !ferror(f) && !fflush(f) && !_commit(_fileno(f));
    if (fclose(f))
      ok = false;
  }
  if (ok &&
      MoveFileExW(temp, dest, (replace ? MOVEFILE_REPLACE_EXISTING : 0) | MOVEFILE_WRITE_THROUGH))
    return true;
  DeleteFileW(temp);
  return fail(format == 3 ? L"PNG export failed. Check the folder and Windows imaging support."
                          : L"Cannot save report. Check free space and file access.");
}
static bool importEntry(const wchar_t *path, Entry &out) {
  using namespace PulseReport;
  errorText = L"";
  Input in;
  if (!path || !in.read(path))
    return fail(L"Choose a readable UTF-8 suite file up to 256 KiB.");
  wchar_t *start = in.text + (*in.text == 0xfeff);
  JSONReader r{start};
  r.ws();
  Entry e = {};
  if (*r.p == '{') {
    if (!readJSON(start, e))
      return fail(L"Expected a complete pulse.suite.v4 JSON file.");
  } else if (!wcsncmp(start, L"Date,", 5) || !wcsncmp(start, L"\"Date\",", 7)) {
    if (!legacyCSV(start, e))
      return fail(L"Invalid legacy suite CSV. Check the profile, passes and workers.");
  } else if (!readCSV(start, e))
    return fail(L"Expected a complete, unedited Pulse suite CSV or JSON file.");
  if (!library::valid(e))
    return fail(L"Invalid configuration, measurements or sample medians.");
  out = e;
  return true;
}
