#define PULSE_LIBRARY_TESTING
#include "../src/storage/Library.h"
#define CHECK(expr)                                                                                \
  do {                                                                                             \
    if (!(expr)) {                                                                                 \
      fprintf(stderr, "Failed line %d: %s\n", __LINE__, #expr);                                    \
      exit(1);                                                                                     \
    }                                                                                              \
  } while (0)

namespace library::detail {
wchar_t fixture[MAX_PATH];
}
using namespace library;
static Entry runsList[200], refs[16];
static Settings opts;
static int runs, refCount;
static bool reload() { return load(runsList, runs, refs, refCount, opts); }

static void writeFile(const wchar_t *name, const void *data, size_t n) {
  wchar_t path[MAX_PATH];
  detail::path(path, name);
  FILE *f = _wfopen(path, L"wb");
  CHECK(f && fwrite(data, 1, n, f) == n && fclose(f) == 0);
}
static void removeFile(const wchar_t *name) {
  wchar_t path[MAX_PATH];
  detail::path(path, name);
  CHECK(DeleteFileW(path));
}
static void isolatedFolder() {
  GUID id;
  wchar_t guid[40];
  CHECK(SUCCEEDED(CoCreateGuid(&id)) && StringFromGUID2(id, guid, 40));
  DWORD n = GetTempPathW(MAX_PATH, detail::fixture);
  CHECK(n && n < MAX_PATH - 88);
  wcscat(detail::fixture, guid);
  CHECK(CreateDirectoryW(detail::fixture, nullptr));
}
static Entry sample() {
  Entry e = {};
  e.method = 4;
  e.passes = 3;
  e.config = preset(1, 8);
  e.elapsed = 3.68;
  wcscpy(e.name, L"Baseline – Ryzen");
  wcscpy(e.notes, L"First pass\n3.5 GHz\t✓");
  wcscpy(e.date, L"2026-01-01");
  wcscpy(e.os, L"Windows");
  wcscpy(e.ram, L"16 GiB");
  e.favorite = true;
  e.background = true;
  e.drive = L'C';
  e.count[1] = 3;
  e.score[1] = 254;
  e.sample[1][0] = 255;
  e.sample[1][1] = 251;
  e.sample[1][2] = 254;
  e.matrixGflops = 25;
  e.gpuMilliseconds = .015;
  e.storageUs[3] = 25;
  return e;
}
static void codec() {
  Entry e = sample(), restored = {};
  unsigned char buf[6000];
  int n = 4;
  CHECK(valid(e));
  CHECK(!encode(e, buf, n));
  n = sizeof(buf);
  CHECK(encode(e, buf, n));
  CHECK(n > 0 && n < 6000 && !decode(restored, buf, n + 1));
  for (int cut = 0; cut < n; cut++)
    CHECK(!decode(restored, buf, cut));
  CHECK(decode(restored, buf, n));
  CHECK(restored.score[1] == 254 && restored.sample[1][2] == 254 && restored.favorite &&
        !wcscmp(restored.notes, e.notes) && restored.background && restored.storageUs[3] == 25 &&
        restored.elapsed == 3.68 && restored.gpuMilliseconds == .015);
  buf[0] ^= 1;
  CHECK(!decode(restored, buf, n));
  // Embedded NUL in the first wire string and invalid bool discriminator.
  buf[0] ^= 1;
  buf[6] = buf[7] = 0;
  CHECK(!decode(restored, buf, n));
  n = sizeof(buf);
  CHECK(encode(e, buf, n));
  buf[4 + 2 + 2 * wcslen(e.date) + 2 + 2 + 2 + 4 + 12 * 8 + 4] = 255;
  CHECK(!decode(restored, buf, n));
  // Filling every string to its upper bound still fits one cloud payload.
  auto fill = [](auto &a) { wmemset(a, L'X', sizeof(a) / sizeof(wchar_t) - 1); };
  fill(e.name);
  fill(e.processor);
  fill(e.gpu);
  fill(e.os);
  fill(e.date);
  fill(e.notes);
  fill(e.ram);
  n = 5996;
  CHECK(encode(e, buf, n) && decode(restored, buf, n) && !wcscmp(restored.notes, e.notes));
  e.count[1] = -1;
  CHECK(!valid(e));
  e = sample();
  e.score[1] = 255;
  CHECK(!valid(e));
  e = sample();
  e.sample[1][1] = NAN;
  CHECK(!valid(e));
  e = sample();
  e.sample[1][5] = 4;
  CHECK(!valid(e));
  e = sample();
  e.config.tests[1] = false;
  CHECK(!valid(e));
  e = sample();
  e.name[0] = 0xd800;
  CHECK(!valid(e));
  e = sample();
  e.config.seconds = INFINITY;
  CHECK(!valid(e));
  e = sample();
  e.config.passes = 10;
  CHECK(!valid(e));
  e = sample();
  e.method = 8;
  CHECK(!valid(e));
}
static void migration() {
  CHECK(reload() && !runs && !refCount && !opts.localHistory);
  LegacyEntry old[2] = {{L"2024-01-01", L"CPU Ω", L"GPU", L'C', 1, {10, 23, 38}},
                        {L"2023-05-05", L"CPU", L"GPU", L'D', 3, {90, 12, 15}}};
  writeFile(L"runs21.dat", old, sizeof(old));
  writeFile(L"ref3-q.dat", old, sizeof(old[0]));
  writeFile(L"ref3-e.dat", old + 1, sizeof(old[0]));
  CHECK(reload() && runs == 2 && refCount == 2 && *status());
  CHECK(runsList[0].method == 3 && !wcscmp(runsList[0].processor, L"CPU Ω") &&
        runsList[0].score[1] == 23 && runsList[0].config.seconds == 1 &&
        !runsList[0].config.threads && !runsList[0].count[1]);
  CHECK(refs[1].config.seconds == 2 && refs[1].config.blocks == 128 && refs[1].score[0] == 90 &&
        refs[1].config.profile == 4);
  Entry migrated;
  LegacyEntry bad = old[0];
  bad.passes = 2;
  CHECK(!upgrade(bad, migrated));
  bad = old[0];
  bad.score[0] = -1;
  CHECK(!upgrade(bad, migrated));
  bad = old[0];
  wmemset(bad.date, L'A', 60);
  CHECK(!upgrade(bad, migrated));
  writeFile(L"runs21.dat", old, sizeof(old) - 1);
  CHECK(!reload() && runs == 1 && refCount == 2);
  writeFile(L"runs21.dat", old, sizeof(old));
  CHECK(reload() && saveReferences(refs, refCount) && saveHistory(runsList, runs));
  CHECK(reload() && runs == 2 && refCount == 2 && refs[1].config.seconds == 2);
  LegacyEntry unchanged[2];
  CHECK(detail::read(L"runs21.dat", unchanged, sizeof(old)) == sizeof(old));
  CHECK(!memcmp(unchanged, old, sizeof(old)));
  CHECK(saveHistory(nullptr, 0) && saveReferences(nullptr, 0));
  CHECK(reload() && !runs && !refCount); // No resurrection after clearing.
  removeFile(L"runs21.dat");
  removeFile(L"ref3-q.dat");
  removeFile(L"ref3-e.dat");
}
static void saveRestore() {
  opts.profile = 3;
  opts.theme = 2;
  opts.reducedMotion = true;
  opts.sound = true;
  opts.custom.memoryMiB = 256;
  opts.custom.seconds = .25;
  opts.custom.tests[2] = false;
  opts.intervalMs = 500;
  opts.rangeSeconds = 300;
  opts.localHistory = true;
  wcscpy(opts.folder, L"D:\\Test folder");
  CHECK(saveSettings(opts));
  opts.retention = 300;
  CHECK(!saveSettings(opts));
  CHECK(reload() && opts.profile == 3 && opts.retention == 100 && opts.custom.memoryMiB == 256 &&
        !opts.custom.tests[2] && opts.rangeSeconds == 300 && opts.reducedMotion && opts.sound &&
        opts.localHistory && !wcscmp(opts.folder, L"D:\\Test folder"));
  writeFile(L"write-v4.lock", "X", 1);
  CHECK(!saveSettings(opts)); // Never open or remove someone else's lock.
  removeFile(L"write-v4.lock");
  auto stale = detail::state;
  CHECK(!saveHistory(nullptr, 1) && !saveHistory(runsList, 201) && !saveReferences(refs, 17));
  for (int i = 0; i < 200; i++) {
    runsList[i] = sample();
    runsList[i].elapsed = i + 1;
  }
  CHECK(saveHistory(runsList, 200) && saveReferences(runsList, 16));
  detail::state = stale;
  CHECK(!saveHistory(nullptr, 0)); // Another process saved after our last load.
  CHECK(reload() && runs == 200 && refCount == 16 && runsList[199].elapsed == 200 &&
        refs[15].elapsed == 16);
  runsList[100].score[1] = NAN;
  CHECK(!saveHistory(runsList, 200));
  CHECK(reload() && runsList[100].score[1] == 254);
}
static void corruptFiles() {
  unsigned char raw[4096];
  const wchar_t *settings = detail::fileNames[detail::Options];
  int n = detail::read(settings, raw, sizeof(raw));
  CHECK(n > 24);
  // Reject a future schema even if its checksum is correct.
  raw[4] = 2;
  memset(raw + 20, 0, 4);
  uint32_t crc = detail::checksum(raw, n);
  memcpy(raw + 20, &crc, 4);
  writeFile(settings, raw, n);
  CHECK(!reload() && !opts.localHistory && runs == 200 && !saveSettings(opts));
  raw[4] = 1;
  memset(raw + 20, 0, 4);
  crc = detail::checksum(raw, n);
  memcpy(raw + 20, &crc, 4);
  raw[n - 1] ^= 1;
  writeFile(settings, raw, n);
  CHECK(!reload() && !opts.localHistory && runs == 200 && *status());
  CHECK(!saveSettings(opts));
  writeFile(detail::fileNames[detail::Runs], raw, 20);
  CHECK(!reload() && !runs && refCount == 16 && !saveHistory(nullptr, 0));
  removeFile(settings);
  removeFile(detail::fileNames[detail::Runs]);
  removeFile(detail::fileNames[detail::Refs]);
  CHECK(reload() && !runs && !refCount && !*status());
}
int main() {
  isolatedFolder();
  codec();
  migration();
  saveRestore();
  corruptFiles();
  CHECK(RemoveDirectoryW(detail::fixture));
  puts("Library tests passed");
}
