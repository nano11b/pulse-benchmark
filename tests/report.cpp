#undef NDEBUG
#define UNICODE
#define _UNICODE
#define CINTERFACE
#define COBJMACROS
#include "../src/reporting/Reports.h"
#include <assert.h>

static wchar_t path[MAX_PATH];
static char bytes[256 * 1024 + 1];
static size_t readReport() {
  FILE *f = _wfopen(path, L"rb");
  assert(f);
  size_t n = fread(bytes, 1, sizeof(bytes), f);
  assert(n && n < sizeof(bytes) && feof(f) && !ferror(f) && !fclose(f));
  bytes[n] = 0;
  return n;
}
static void saveBytes(const char *data, size_t n) {
  FILE *f = _wfopen(path, L"wb");
  assert(f);
  assert(fwrite(data, 1, n, f) == n && !fclose(f));
}
static void reject() {
  Entry out = {};
  out.method = -7;
  assert(!importEntry(path, out) && out.method == -7 && *reportError());
}
static void legacy() {
  static constexpr char csv[] =
      "Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume\r\n"
      "2026-01-01,Processor,Single thread,M iter/s,12,11,12,13,OK,8,Extended,CPU,GPU,C:\r\n"
      "2026-01-01,Processor,Multi-thread,M iter/s,22,23,22,21,OK,8,Extended,CPU,GPU,C:\r\n"
      "2026-01-01,Processor,Integer mix,M ops/s,32,32,31,33,OK,8,Extended,CPU,GPU,C:\r\n";
  saveBytes(csv, sizeof(csv) - 1);
  Entry e = {};
  assert(importEntry(path, e) && e.method == 3 && e.score[1] == 22 && e.count[1] == 0 &&
         e.passes == 3);
  for (int i = 0; i < 2; i++) {
    assert(exportEntry(path, e, i, false) && importEntry(path, e) && e.score[2] == 32);
  }
  strcpy(bytes, csv);
  strstr(bytes, "8,Extended")[0] = '7';
  saveBytes(bytes, sizeof(csv) - 1);
  reject();
  strcpy(bytes, csv);
  strstr(bytes, "11,12,13")[3] = '9';
  saveBytes(bytes, sizeof(csv) - 1);
  reject();
}
int main() {
  wchar_t dir[MAX_PATH];
  DWORD n = GetTempPathW(MAX_PATH, dir);
  assert(n && n < MAX_PATH && GetTempFileNameW(dir, L"rpt", 0, path));
  Entry e = {};
  e.method = 4;
  e.passes = 3;
  e.config = preset(1, 8);
  wcscpy(e.date, L"2026-08-12");
  wcscpy(e.processor, L"Example CPU");
  wcscpy(e.gpu, L"Example GPU");
  e.drive = L'C';
  wcscpy(e.name, L"=Test, \"Ütf8\"");
  wcscpy(e.notes, L"'one\r\ntwo<script>&");
  e.favorite = true;
  e.background = true;
  e.elapsed = 34.1;
  for (int i = 0; i < N; ++i) {
    e.count[i] = 3;
    e.score[i] = e.sample[i][0] = 1.23456789 * (i + 1);
    e.sample[i][1] = e.score[i] * .99;
    e.sample[i][2] = e.score[i] * 1.01;
  }
  e.matrixGflops = 55.5;
  e.gpuMilliseconds = .01666;
  e.gpuCopyGBs = 12.34;
  e.storageUs[3] = 1200;
  assert(library::valid(e));
  for (int i = 0; i < 4; i++) {
    assert(exportEntry(path, e, i, false));
    size_t len = readReport();
    if (i == 3) {
      assert(len > 1000 && !memcmp(bytes, "\x89PNG\r\n\x1a\n", 8));
      continue;
    }
    if (i == 2) {
      assert(strstr(bytes, "&lt;script&gt;&amp;") && !strstr(bytes, "<script>"));
      assert(exportEntry(path, e, i, true));
      readReport();
      assert(!strstr(bytes, "Example") && !strstr(bytes, "Test,") && !strstr(bytes, "2026-08-12"));
      continue;
    }
    if (i == 0)
      assert(strstr(bytes, "\"'=Test,"));
    Entry out = {};
    assert(importEntry(path, out));
    assert(out.favorite && out.background && !wcscmp(out.name, e.name) &&
           !wcscmp(out.notes, e.notes));
    assert(out.config.threads == 8 && out.gpuMilliseconds == e.gpuMilliseconds);
    assert(!exportEntry(path, e, i, true, false));
    assert(importEntry(path, out) && out.favorite);
    auto tag = strstr(bytes, "pulse.suite.v4");
    assert(tag);
    tag[13] = '5';
    saveBytes(bytes, len);
    reject();
    tag[13] = '4';
    saveBytes(bytes, len / 2);
    reject();
    bytes[len] = 0;
    saveBytes(bytes, len + 1);
    reject();
    bytes[len] = 'X';
    saveBytes(bytes, len + 1);
    reject();
    assert(exportEntry(path, e, i, true));
    assert(importEntry(path, out));
    assert(!out.name[0] && !out.notes[0] && !out.favorite && !out.drive &&
           !wcscmp(out.processor, L"Withheld"));
  }
  FILE *f = _wfopen(path, L"wb");
  assert(f && printJSON(f, e, false) && !fclose(f));
  size_t len = readReport();
  auto k = strstr(bytes, "\"median\":1.");
  assert(k);
  k[9] = '8';
  saveBytes(bytes, len);
  reject();
  k[9] = '1';
  auto dup = strstr(bytes, "\"background\"");
  assert(dup);
  memcpy(dup, "\"method\"    ", 12);
  saveBytes(bytes, len);
  reject();
  for (auto &ch : bytes)
    ch = 'X';
  saveBytes(bytes, sizeof(bytes));
  reject();
  Entry partial = {};
  partial.method = 4;
  partial.config = preset(3, 1);
  partial.passes = partial.config.passes = partial.count[0] = MaxPasses;
  partial.config.tests[5] = false;
  partial.config.enabled[3] = false;
  for (int k = 0; k < MaxPasses; k++)
    partial.sample[0][k] = 1 + k;
  partial.score[0] = 5;
  wcscpy(partial.notes, L"@name \\ \U0001f3c1");
  for (int format = 0; format < 2; format++) {
    Entry out = {};
    assert(exportEntry(path, partial, format, false) && importEntry(path, out));
    assert(!wcscmp(out.notes, partial.notes) && out.count[0] == MaxPasses && out.score[0] == 5 &&
           out.sample[0][8] == 9 && !out.config.enabled[3] && !out.config.tests[5] &&
           !out.count[1]);
  }
  legacy();
  assert(DeleteFileW(path));
  puts("Reports passed.");
}
