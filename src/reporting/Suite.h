#pragma once
#include "../core/Model.h"
#include "Text.h"

namespace PulseReport {
constexpr auto schema = L"pulse.suite.v4";
inline void anonymize(Entry &e) {
  assign(e.date, L"Withheld");
  assign(e.processor, L"Withheld");
  assign(e.gpu, L"Withheld");
  e.ram[0] = e.os[0] = e.drive = e.name[0] = e.notes[0] = 0;
  e.favorite = false;
}

// A single table of typed metadata drives the JSON object and CSV columns.
// Decode masks separately to reject bits unknown to this version.
struct Field {
  const wchar_t *key;
  enum Kind { Text, Int, Flag, Real } kind;
  void *address;
  size_t limit = 0;
  template <size_t Len>
  Field(const wchar_t *k, wchar_t (&s)[Len]) : key(k), kind(Text), address(s), limit(Len) {}
  Field(const wchar_t *k, int &n) : key(k), kind(Int), address(&n) {}
  Field(const wchar_t *k, bool &v) : key(k), kind(Flag), address(&v) {}
  Field(const wchar_t *k, double &d) : key(k), kind(Real), address(&d) {}
  bool write(FILE *f, Encoding enc) const {
    switch (kind) {
    case Text:
      return writeString(f, (wchar_t *)address, enc);
    case Int:
      return fprintf(f, "%d", *(int *)address) >= 0;
    case Flag:
      return fprintf(f, "%d", (int)*(bool *)address) >= 0;
    case Real:
      return fprintf(f, "%.17g", *(double *)address) >= 0;
    }
    return false;
  }
  bool read(JSONReader *j, const wchar_t *s = nullptr) {
    if (kind == Text) {
      if (j)
        s = j->string();
      if (!s || wcslen(s) >= limit)
        return false;
      wcscpy((wchar_t *)address, s);
      return true;
    }
    double n;
    if (!(j ? j->real(n) : decimal(s, n)) || n < 0)
      return false;
    if (kind == Real) {
      *(double *)address = n;
      return true;
    }
    if (n > INT_MAX || floor(n) != n)
      return false;
    if (kind == Int) {
      *(int *)address = (int)n;
      return true;
    }
    if (n > 1)
      return false;
    *(bool *)address = n != 0;
    return true;
  }
};
struct Metadata {
  Entry &e;
  Plan &c;
  int enabled = 0, tests = 0;
  wchar_t volume[2] = {};
  wchar_t version[24] = L"pulse.suite.v4";
  Field fields[33] = {{L"method", e.method},
                      {L"profile", c.profile},
                      {L"passes", c.passes},
                      {L"seconds", c.seconds},
                      {L"threads", c.threads},
                      {L"memoryMiB", c.memoryMiB},
                      {L"memoryThreads", c.memoryThreads},
                      {L"queueDepth", c.queueDepth},
                      {L"blocks", c.blocks},
                      {L"groupMask", enabled},
                      {L"testMask", tests},
                      {L"date", e.date},
                      {L"cpu", e.processor},
                      {L"gpu", e.gpu},
                      {L"drive", volume},
                      {L"ram", e.ram},
                      {L"os", e.os},
                      {L"name", e.name},
                      {L"notes", e.notes},
                      {L"favorite", e.favorite},
                      {L"elapsed", e.elapsed},
                      {L"background", e.background},
                      {L"seqReadUs", e.storageUs[0]},
                      {L"seqWriteUs", e.storageUs[1]},
                      {L"randomReadUs", e.storageUs[2]},
                      {L"randomWriteUs", e.storageUs[3]},
                      {L"gpuMilliseconds", e.gpuMilliseconds},
                      {L"matrixGflops", e.matrixGflops},
                      {L"cache16KiBNs", e.cacheNs[0]},
                      {L"cache256KiBNs", e.cacheNs[1]},
                      {L"cache4MiBNs", e.cacheNs[2]},
                      {L"gpuCopyGBs", e.gpuCopyGBs},
                      {L"format", version}};
  static constexpr int count = sizeof(fields) / sizeof(Field);
  explicit Metadata(Entry &run) : e(run), c(run.config) {
    volume[0] = e.drive;
    for (int i = 0; i < 4; ++i)
      if (c.enabled[i])
        enabled |= 1 << i;
    for (int i = 0; i < N; ++i)
      if (c.tests[i])
        tests |= 1 << i;
  }
  bool finish() {
    if (wcscmp(version, schema) || enabled >= 16 || tests >= (1 << N))
      return false;
    e.passes = c.passes;
    e.drive = volume[0];
    for (int i = 0; i < 4; ++i)
      c.enabled[i] = (enabled >> i) & 1;
    for (int i = 0; i < N; ++i)
      c.tests[i] = (tests >> i) & 1;
    return true;
  }
};
inline bool writeJSON(FILE *f, Entry &e) {
  Metadata m(e);
  fputs("{\n", f);
  for (auto &field : m.fields) {
    if (!writeString(f, field.key, Encoding::JSON))
      return false;
    fputc(':', f);
    if (!field.write(f, Encoding::JSON))
      return false;
    fputs(",\n", f);
  }
  fputs("\"measurements\":[\n", f);
  for (int i = 0; i < N; ++i) {
    fprintf(f, "%s{\"test\":", i ? ",\n" : "");
    if (!writeString(f, jobs[i], Encoding::JSON))
      return false;
    fputs(",\"unit\":", f);
    if (!writeString(f, units[i], Encoding::JSON))
      return false;
    fprintf(f, ",\"median\":%.17g,\"samples\":[", e.score[i]);
    for (int j = 0; j < e.count[i]; ++j)
      fprintf(f, "%s%.17g", j ? "," : "", e.sample[i][j]);
    fputs("]}", f);
  }
  return fputs("\n]}\n", f) >= 0 && !ferror(f);
}
inline bool readJSON(wchar_t *s, Entry &e) {
  JSONReader j{s};
  Metadata m(e);
  const wchar_t *keys[Metadata::count + 1];
  for (int i = 0; i < Metadata::count; i++)
    keys[i] = m.fields[i].key;
  keys[Metadata::count] = L"measurements";
  bool ok = j.object(keys, [&](int index) {
    if (index < Metadata::count)
      return m.fields[index].read(&j);
    if (!j.take('['))
      return false;
    for (int i = 0; i < N; ++i) {
      const wchar_t *testKeys[] = {L"test", L"unit", L"median", L"samples"};
      if (i && !j.take(','))
        return false;
      if (!j.object(testKeys, [&](int k) {
            if (k < 2) {
              auto v = j.string();
              return v && !wcscmp(v, k ? units[i] : jobs[i]);
            }
            if (k == 2)
              return j.real(e.score[i]);
            if (!j.take('['))
              return false;
            if (j.take(']'))
              return true;
            do {
              int &n = e.count[i];
              if (n >= MaxPasses || !j.real(e.sample[i][n]))
                return false;
              ++n;
            } while (j.take(','));
            return j.take(']');
          }))
        return false;
    }
    return j.take(']');
  });
  j.ws();
  return ok && !*j.p && m.finish();
}
constexpr int offset = 4 + MaxPasses;
inline bool writeCSV(FILE *f, Entry &e) {
  Metadata m(e);
  fputs("\xef\xbb\xbfGroup,Test,Unit,Median", f);
  for (int n = 1; n <= MaxPasses; n++)
    fprintf(f, ",Pass %d", n);
  for (auto &field : m.fields) {
    fputc(',', f);
    if (!writeString(f, field.key, Encoding::CSV))
      return false;
  }
  fputs("\r\n", f);
  for (int i = 0; i < N; ++i) {
    const wchar_t *labels[] = {groups[groupOf(i)], jobs[i], units[i]};
    for (auto s : labels) {
      if (!writeString(f, s, Encoding::CSV))
        return false;
      fputc(',', f);
    }
    if (e.score[i])
      fprintf(f, "%.17g", e.score[i]);
    for (int k = 0; k < MaxPasses; k++) {
      fputc(',', f);
      if (k < e.count[i])
        fprintf(f, "%.17g", e.sample[i][k]);
    }
    for (auto &field : m.fields) {
      fputc(',', f);
      if (!field.write(f, Encoding::CSV))
        return false;
    }
    fputs("\r\n", f);
  }
  return !ferror(f);
}
inline bool readCSV(wchar_t *p, Entry &e) {
  Metadata m(e);
  wchar_t *row[offset + Metadata::count], *first[Metadata::count] = {};
  if (!csvRow(p, row) || wcscmp(row[0], L"Group") || wcscmp(row[1], L"Test") ||
      wcscmp(row[2], L"Unit") || wcscmp(row[3], L"Median"))
    return false;
  for (int j = 0; j < MaxPasses; ++j) {
    wchar_t title[16];
    swprintf(title, 16, L"Pass %d", j + 1);
    if (wcscmp(row[4 + j], title))
      return false;
  }
  for (int k = 0; k < Metadata::count; k++)
    if (wcscmp(row[offset + k], m.fields[k].key))
      return false;
  for (int i = 0; i < N; ++i) {
    if (!csvRow(p, row) || wcscmp(row[0], groups[groupOf(i)]) || wcscmp(row[1], jobs[i]) ||
        wcscmp(row[2], units[i]))
      return false;
    for (int k = 0; k < Metadata::count; k++) {
      auto value = row[offset + k];
      if (!i) {
        first[k] = value;
        if (!m.fields[k].read(nullptr, value))
          return false;
      } else if (wcscmp(first[k], value))
        return false;
    }
    if (*row[3] && !decimal(row[3], e.score[i]))
      return false;
    for (int j = 0; j < MaxPasses; j++) {
      if (!*row[4 + j])
        continue;
      if (e.count[i] != j || !decimal(row[4 + j], e.sample[i][j]))
        return false;
      ++e.count[i];
    }
  }
  return !*p && m.finish();
}
inline bool legacyCSV(wchar_t *p, Entry &e) {
  static const wchar_t *columns[] = {L"Date",    L"Group",  L"Test",   L"Unit",   L"Median",
                                     L"Pass 1",  L"Pass 2", L"Pass 3", L"Status", L"Workers",
                                     L"Profile", L"CPU",    L"GPU",    L"Volume"};
  wchar_t *row[14];
  bool visited[N] = {};
  library::LegacyEntry old = {};
  if (!csvRow(p, row, true))
    return false;
  for (int i = 0; i < 14; i++)
    if (wcscmp(row[i], columns[i]))
      return false;
  int rows = 0;
  double workers = 0;
  while (*p) {
    if (!csvRow(p, row, true))
      return false;
    int i = 0;
    while (i < N && wcscmp(jobs[i], row[2]))
      ++i;
    if (i == N || visited[i] || wcscmp(row[1], groups[groupOf(i)]) || wcscmp(row[3], units[i]))
      return false;
    visited[i] = true;
    int n = !wcscmp(row[10], L"Quick") ? 1 : !wcscmp(row[10], L"Extended") ? 3 : 0;
    double w;
    if (!n || !decimal(row[9], w) || w < 1 || w > 256 || w != floor(w) ||
        (row[13][0] && wcscmp(row[13] + 1, L":") && row[13][1]))
      return false;
    if (!rows++) {
      if (!assign(old.date, row[0]) || !assign(old.processor, row[11]) || !assign(old.gpu, row[12]))
        return false;
      old.passes = n;
      old.drive = row[13][0];
      workers = w;
    }
    if (n != old.passes || workers != w || wcscmp(old.date, row[0]) ||
        wcscmp(old.processor, row[11]) || wcscmp(old.gpu, row[12]) || old.drive != row[13][0])
      return false;
    bool absent = !wcscmp(row[8], L"Unavailable");
    if (absent ? *row[4] != 0
               : (wcscmp(row[8], L"OK") || !decimal(row[4], old.score[i]) || old.score[i] <= 0))
      return false;
    double a[3] = {};
    for (int j = 0; j < 3; ++j) {
      if (absent || j >= n) {
        if (*row[5 + j])
          return false;
        continue;
      }
      if (!decimal(row[5 + j], a[j]) || a[j] <= 0 || a[j] > 1e15)
        return false;
    }
    double median = n == 1 ? a[0] : fmax(fmin(a[0], a[1]), fmin(fmax(a[0], a[1]), a[2]));
    if (fabs(median - old.score[i]) > .00001)
      return false;
  }
  return rows && library::upgrade(old, e);
}
} // namespace PulseReport
