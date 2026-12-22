#pragma once

#include "../core/Statistics.h"
#include <windows.h>
#include <shlobj.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

// UI-thread API. A malformed file disables writes to that file for the session.
// Legacy summaries have no sample data or thread count. Never invent those.
namespace library {
struct LegacyEntry {
  wchar_t date[60], processor[160], gpu[160], drive;
  int passes;
  double score[12];
};
static_assert(sizeof(LegacyEntry) == 864 && offsetof(LegacyEntry, passes) == 764 &&
              offsetof(LegacyEntry, score) == 768);

namespace detail {
template <size_t N> bool textOK(const wchar_t (&s)[N], bool multiline = false) {
  for (size_t i = 0; i < N; ++i) {
    wchar_t c = s[i];
    if (!c)
      return true;
    if (c < 32 && !(multiline && (c == '\r' || c == '\n' || c == '\t')))
      return false;
    if (c >= 0xd800 && c <= 0xdfff) {
      if (c >= 0xdc00 || ++i >= N || s[i] < 0xdc00 || s[i] > 0xdfff)
        return false;
    }
  }
  return false;
}

// Encode the fields explicitly. C++ padding and string tails are never saved.
// Wire scalars use Windows x64 little-endian representation, including UTF-16.
struct Cursor {
  unsigned char *p;
  size_t left;
  bool writing;

  bool bytes(void *field, size_t size) {
    if (size > left)
      return false;
    if (writing)
      memcpy(p, field, size);
    else
      memcpy(field, p, size);
    p += size;
    left -= size;
    return true;
  }

  template <class T> bool field(T &value) { return bytes(&value, sizeof(value)); }
  bool field(bool &value) {
    uint8_t b = value;
    if (!field(b) || b > 1)
      return false;
    value = b != 0;
    return true;
  }
  template <size_t N> bool field(wchar_t (&s)[N]) {
    uint16_t n = writing ? (uint16_t)wcslen(s) : 0;
    if (!field(n) || n >= N || !bytes(s, sizeof(wchar_t) * n))
      return false;
    s[n] = 0;
    return wcslen(s) == n;
  }
};

inline bool planOK(const Plan &p, bool old = false) {
  if (p.passes < 1 || p.passes > MaxPasses || p.blocks < 1 || p.blocks > 1024 ||
      !(p.seconds >= .1 && p.seconds <= 30) || p.threads < 0 || p.threads > 256 ||
      p.memoryMiB < 1 || p.memoryMiB > 4096 || p.memoryThreads < 1 || p.memoryThreads > 32 ||
      p.queueDepth < 1 || p.queueDepth > 32 || p.profile < 0 || p.profile > 4)
    return false;
  if (!old)
    return p.threads != 0;
  return p.profile == 4 && !p.threads &&
         ((p.passes == 1 && p.blocks == 32 && p.seconds == 1) ||
          (p.passes == 3 && p.blocks == 128 && p.seconds == 2));
}

inline bool io(Cursor &c, Plan &p) {
  for (auto &on : p.enabled)
    if (!c.field(on))
      return false;
  if (!c.field(p.passes) || !c.field(p.blocks) || !c.field(p.seconds) || !c.field(p.threads) ||
      !c.field(p.memoryMiB) || !c.field(p.memoryThreads) || !c.field(p.queueDepth) ||
      !c.field(p.profile))
    return false;
  for (auto &on : p.tests)
    if (!c.field(on))
      return false;
  return true;
}

inline bool io(Cursor &c, Settings &s) {
  return c.field(s.theme) && c.field(s.profile) && c.field(s.retention) && c.field(s.intervalMs) &&
         c.field(s.rangeSeconds) && io(c, s.custom) && c.field(s.reducedMotion) &&
         c.field(s.sound) && c.field(s.localHistory) && c.field(s.folder);
}

inline bool io(Cursor &c, Entry &e) {
  uint32_t tag = 0x01344550; // PE4, schema 1
  return c.field(tag) && tag == 0x01344550 && c.field(e.date) && c.field(e.processor) &&
         c.field(e.gpu) && c.field(e.drive) && c.field(e.passes) && c.field(e.score) &&
         c.field(e.method) && io(c, e.config) && c.field(e.name) && c.field(e.notes) &&
         c.field(e.favorite) && c.field(e.elapsed) && c.field(e.sample) && c.field(e.count) &&
         c.field(e.storageUs) && c.field(e.gpuMilliseconds) && c.field(e.matrixGflops) &&
         c.field(e.cacheNs) && c.field(e.gpuCopyGBs) && c.field(e.background) && c.field(e.ram) &&
         c.field(e.os);
}

// Reject NaNs, infinities and implausibly large numbers even in optional fields.
inline bool measurement(double v) { return v >= 0 && v <= 1e15; }

inline bool samplesOK(const Entry &e, int i) {
  int n = e.count[i];
  double score = e.score[i];
  if (!measurement(score) || (score && score < 1e-6) || (score && !selected(e.config, i)))
    return false;
  if (e.method == 3) {
    if (n)
      return false; // Legacy files contained medians only.
  } else if (n != (score ? e.passes : 0))
    return false;
  for (int j = n; j < MaxPasses; j++)
    if (e.sample[i][j] != 0)
      return false;
  if (!n)
    return true;
  for (int j = 0; j < n; j++) {
    double x = e.sample[i][j];
    if (!measurement(x) || x < 1e-6)
      return false;
  }
  double median = stats::describe(e.sample[i], n).median;
  return fabs(median - score) <= median * 1e-12;
}
} // namespace detail

inline bool valid(const Entry &e) {
  using namespace detail;
  if ((e.method != 3 && e.method != 4) || !planOK(e.config, e.method == 3) ||
      e.passes != e.config.passes || !textOK(e.date) || !textOK(e.processor) || !textOK(e.gpu) ||
      !textOK(e.ram) || !textOK(e.os) || !textOK(e.name) || !textOK(e.notes, true) ||
      !measurement(e.elapsed) || !measurement(e.gpuMilliseconds) || !measurement(e.gpuCopyGBs) ||
      !measurement(e.matrixGflops))
    return false;
  wchar_t d = e.drive;
  if (d && d != L'?' && d != L'\\' && !(d >= L'A' && d <= L'Z') && !(d >= L'a' && d <= L'z'))
    return false;
  for (double n : e.storageUs)
    if (!measurement(n))
      return false;
  for (double n : e.cacheNs)
    if (!measurement(n))
      return false;
  bool any = false;
  for (int i = 0; i < N; i++) {
    if (!samplesOK(e, i))
      return false;
    any |= e.score[i] > 0;
  }
  return any;
}

inline bool valid(const Settings &s) {
  return s.theme >= 0 && s.theme <= 2 && s.profile >= 0 && s.profile <= 4 && s.retention >= 1 &&
         s.retention <= 200 &&
         (s.intervalMs == 500 || s.intervalMs == 1000 || s.intervalMs == 2000 ||
          s.intervalMs == 5000) &&
         (s.rangeSeconds == 30 || s.rangeSeconds == 60 || s.rangeSeconds == 120 ||
          s.rangeSeconds == 300) &&
         s.custom.profile == 3 && detail::planOK(s.custom) && detail::textOK(s.folder);
}

inline bool upgrade(const LegacyEntry &old, Entry &out) {
  if ((old.passes != 1 && old.passes != 3) || !old.date[0] || !detail::textOK(old.date) ||
      !detail::textOK(old.processor) || !detail::textOK(old.gpu))
    return false;
  Entry e = {};
  wcscpy(e.date, old.date);
  wcscpy(e.processor, old.processor);
  wcscpy(e.gpu, old.gpu);
  e.drive = old.drive;
  e.method = 3;
  e.config = preset(4, 0);
  e.passes = e.config.passes = old.passes;
  if (e.passes == 3) {
    e.config.blocks = 128;
    e.config.seconds = 2;
  }
  memcpy(e.score, old.score, sizeof(e.score));
  if (!valid(e))
    return false;
  out = e;
  return true;
}

// size is the available capacity on input, used bytes on success.
inline bool encode(const Entry &e, unsigned char *buffer, int &size) {
  if (!valid(e) || size < 0 || !buffer)
    return false;
  Entry copy = e;
  detail::Cursor c = {buffer, (size_t)size, true};
  if (!detail::io(c, copy))
    return false;
  size -= int(c.left);
  return true;
}

inline bool decode(Entry &out, unsigned char *buffer, int size) {
  if (!buffer || size <= 0 || size > 6000)
    return false;
  Entry e = {};
  detail::Cursor c = {buffer, (size_t)size, false};
  if (!detail::io(c, e) || c.left || !valid(e))
    return false;
  out = e;
  return true;
}

namespace detail {
enum Kind { Runs, Refs, Options };
constexpr int limit[] = {200, 16, 1};
constexpr const wchar_t *fileNames[] = {L"history-v4.bin", L"references-v4.bin",
                                        L"settings-v4.bin"};
struct Stamp {
  bool present;
  uint32_t crc;
};
struct State {
  wchar_t base[MAX_PATH];
  bool ready, blocked[3];
  Stamp last[3];
  const wchar_t *notice;
};
static State state;

struct File {
  HANDLE h;
  explicit File(HANDLE handle) : h(handle) {}
  File(const File &) = delete;
  File &operator=(const File &) = delete;
  ~File() { close(); }
  bool close() {
    HANDLE old = h;
    h = INVALID_HANDLE_VALUE;
    return old == INVALID_HANDLE_VALUE || CloseHandle(old);
  }
};
struct Buffer {
  unsigned char *p;
  explicit Buffer(size_t n) : p((unsigned char *)malloc(n)) {}
  Buffer(const Buffer &) = delete;
  Buffer &operator=(const Buffer &) = delete;
  ~Buffer() { free(p); }
};

inline bool init() {
#ifdef PULSE_LIBRARY_TESTING
  // Tests must never fall back to the current user's directory.
  extern wchar_t fixture[MAX_PATH];
  if (!fixture[0] || wcslen(fixture) > MAX_PATH - 48)
    return false;
  wcscpy(state.base, fixture);
#else
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, nullptr, 0,
                              state.base)) ||
      wcslen(state.base) > MAX_PATH - 60)
    return false;
  wcscat(state.base, L"\\PulseBench");
#endif
  if (!CreateDirectoryW(state.base, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
    return false;
  DWORD attr = GetFileAttributesW(state.base);
  if (!(attr & FILE_ATTRIBUTE_DIRECTORY) || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
    return false;
  wcscat(state.base, L"\\");
  return state.ready = true;
}

inline void path(wchar_t (&out)[MAX_PATH], const wchar_t *leaf) {
  wcscpy(out, state.base);
  wcscat(out, leaf);
}

// Returns 0 for missing, -1 for unreadable, oversized or empty.
inline int read(const wchar_t *leaf, void *out, int cap) {
  wchar_t name[MAX_PATH];
  path(name, leaf);
  File f(CreateFileW(name, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                     FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
  if (f.h == INVALID_HANDLE_VALUE)
    return GetLastError() == ERROR_FILE_NOT_FOUND ? 0 : -1;
  BY_HANDLE_FILE_INFORMATION info;
  DWORD n;
  if (!GetFileInformationByHandle(f.h, &info) ||
      (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || info.nFileSizeHigh ||
      info.nFileSizeLow == 0 || info.nFileSizeLow > DWORD(cap) ||
      !ReadFile(f.h, out, info.nFileSizeLow, &n, nullptr) || n != info.nFileSizeLow)
    return -1;
  return (int)n;
}

struct Header {
  uint32_t magic, version, kind, count, bytes, crc;
};
static_assert(sizeof(Header) == 24);
constexpr uint32_t signature = 0x34424c50; // PLB4
inline uint32_t checksum(const unsigned char *p, int size) {
  uint32_t crc = 0xffffffff;
  for (int i = 0; i < size; i++) {
    crc ^= p[i];
    for (int bit = 0; bit < 8; bit++)
      crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
  }
  return ~crc;
}
inline int capacity(Kind k) { return sizeof(Header) + limit[k] * 6000; }

// Validate the entire collection before publishing any records. A stale session
// reuses the same check under an exclusive write lock before replacing a file.
inline bool snapshot(Kind k, unsigned char *buf, Stamp &stamp, Header &header) {
  int n = read(fileNames[k], buf, capacity(k));
  if (!n) {
    stamp = {};
    return true;
  }
  if (n < int(sizeof(Header)))
    return false;
  memcpy(&header, buf, sizeof(header));
  if (header.magic != signature || header.version != 1 || header.kind != uint32_t(k) ||
      header.count > uint32_t(limit[k]) || (k == Options && header.count != 1) ||
      header.bytes != n - sizeof(Header))
    return false;
  stamp = {true, header.crc};
  memset(buf + offsetof(Header, crc), 0, sizeof(header.crc));
  return stamp.crc == checksum(buf, n);
}

template <class T> bool restore(Kind k, T *dest, int &count) {
  int cap = capacity(k);
  Buffer buf(cap);
  Header h = {};
  if (!buf.p || !snapshot(k, buf.p, state.last[k], h))
    return false;
  if (!state.last[k].present)
    return true;
  Cursor c = {buf.p + sizeof(h), h.bytes, false};
  for (uint32_t i = 0; i < h.count; i++) {
    T item = {};
    if (!io(c, item) || !valid(item))
      return false;
    dest[i] = item;
  }
  if (c.left)
    return false;
  count = (int)h.count;
  return true;
}

inline bool replace(Kind k, unsigned char *data, int n, uint32_t crc) {
  wchar_t lock[MAX_PATH], dest[MAX_PATH], temp[MAX_PATH];
  path(lock, L"write-v4.lock");
  File guard(CreateFileW(lock, GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                         FILE_FLAG_DELETE_ON_CLOSE, nullptr));
  if (guard.h == INVALID_HANDLE_VALUE)
    return false;
  Stamp previous = {};
  Header header = {};
  Buffer check(capacity(k));
  if (!check.p || !snapshot(k, check.p, previous, header) ||
      state.last[k].present != previous.present || state.last[k].crc != previous.crc)
    return false;
  GUID id;
  wchar_t suffix[44];
  if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, suffix, 40))
    return false;
  wcscat(suffix, L".tmp");
  path(temp, suffix);
  File out(
      CreateFileW(temp, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
  if (out.h == INVALID_HANDLE_VALUE)
    return false;
  DWORD written;
  bool done = WriteFile(out.h, data, n, &written, nullptr) && written == DWORD(n) &&
              FlushFileBuffers(out.h);
  done = out.close() && done;
  path(dest, fileNames[k]);
  if (!done ||
      !MoveFileExW(temp, dest,
                   MOVEFILE_WRITE_THROUGH | (previous.present ? MOVEFILE_REPLACE_EXISTING : 0))) {
    DeleteFileW(temp);
    return false;
  }
  state.last[k] = {true, crc};
  return true;
}

template <class T> bool store(Kind k, const T *src, int count) {
  if (!state.ready || state.blocked[k] || count < 0 || count > limit[k] || (!src && count))
    return false;
  int cap = capacity(k);
  Buffer buf(cap);
  if (!buf.p)
    return false;
  Cursor c = {buf.p + sizeof(Header), cap - sizeof(Header), true};
  for (int i = 0; i < count; i++) {
    T item = src[i];
    if (!valid(item) || !io(c, item))
      return false;
  }
  int n = cap - int(c.left);
  Header h = {signature, 1, uint32_t(k), uint32_t(count), uint32_t(n - sizeof(Header)), 0};
  memcpy(buf.p, &h, sizeof(h));
  h.crc = checksum(buf.p, n);
  memcpy(buf.p, &h, sizeof(h));
  return replace(k, buf.p, n, h.crc);
}

template <class T> bool save(Kind k, const T *src, int count) {
  if (store(k, src, count))
    return true;
  state.notice = k == Options ? L"Settings could not be saved. Check files or restart Pulse."
                 : k == Refs  ? L"References could not be saved. Check files or restart Pulse."
                              : L"History could not be saved. Check files or restart Pulse.";
  return false;
}

// Recover intact summaries from partially damaged legacy history. Nothing is
// written to the old paths. Quick and Extended references migrate independently.
inline bool migrate(const wchar_t *leaf, Entry *dest, int &count, int passes) {
  LegacyEntry old[20];
  int n = read(leaf, old, passes ? int(sizeof(old[0])) : int(sizeof(old)));
  if (n < 0)
    return false;
  bool ok = n % sizeof(old[0]) == 0;
  for (size_t i = 0; i < size_t(n) / sizeof(old[0]); i++) {
    if ((passes && old[i].passes != passes) || !upgrade(old[i], dest[count])) {
      ok = false;
      continue;
    }
    if (passes)
      wcscpy(dest[count].name, passes == 1 ? L"Legacy Quick" : L"Legacy Extended");
    ++count;
  }
  return ok;
}
} // namespace detail

inline const wchar_t *status() { return detail::state.notice ? detail::state.notice : L""; }

// Caller supplies 200 history slots and 16 reference slots. A false return can
// still leave independently valid libraries available to the UI.
inline bool load(Entry *history, int &runs, Entry *refs, int &refCount, Settings &settings) {
  using namespace detail;
  state = {};
  runs = refCount = 0;
  settings = Settings{};
  if (!init()) {
    state.notice = L"Local Pulse storage unavailable. Changes will be temporary.";
    return false;
  }
  int ignored = 0;
  state.blocked[Options] = !restore(Options, &settings, ignored);
  if (state.blocked[Options])
    settings = Settings{};
  state.blocked[Runs] = !restore(Runs, history, runs);
  state.blocked[Refs] = !restore(Refs, refs, refCount);
  bool legacyOK = true;
  if (!state.blocked[Runs] && !state.last[Runs].present)
    legacyOK = migrate(L"runs21.dat", history, runs, 0);
  if (!state.blocked[Refs] && !state.last[Refs].present) {
    legacyOK &= migrate(L"ref3-q.dat", refs, refCount, 1);
    legacyOK &= migrate(L"ref3-e.dat", refs, refCount, 3);
  }
  for (bool block : state.blocked)
    if (block) {
      state.notice = L"Invalid or unreadable local file. Saving to it is disabled.";
      return false;
    }
  if (!legacyOK)
    state.notice = L"Some legacy data could not be read. Originals are unchanged.";
  else if ((!state.last[Runs].present && runs) || (!state.last[Refs].present && refCount))
    state.notice = L"Legacy results loaded. Original files are unchanged.";
  return legacyOK;
}

inline bool saveHistory(const Entry *entries, int n) {
  return detail::save(detail::Runs, entries, n);
}
inline bool saveReferences(const Entry *entries, int n) {
  return detail::save(detail::Refs, entries, n);
}
inline bool saveSettings(const Settings &s) { return detail::save(detail::Options, &s, 1); }

} // namespace library
