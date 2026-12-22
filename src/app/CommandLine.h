#pragma once
static BOOL WINAPI interruptSuite(DWORD code) {
  if (code != CTRL_C_EVENT && code != CTRL_BREAK_EVENT)
    return FALSE;
  InterlockedExchange(&cancel, 1);
  return TRUE;
}
static int number(const wchar_t *s, int lo, int hi) {
  wchar_t *end;
  long n = wcstol(s, &end, 10);
  return end != s && !*end && n >= lo && n <= hi ? (int)n : -1;
}
static int formatOf(const wchar_t *path) {
  const wchar_t *ext = wcsrchr(path, '.');
  if (!ext)
    return -1;
  const wchar_t *types[] = {L".csv", L".json", L".html", L".png"};
  for (int i = 0; i < 4; i++)
    if (!_wcsicmp(types[i], ext))
      return i;
  return -1;
}
static bool testList(wchar_t *str) {
  memset(plan.tests, 0, sizeof(plan.tests));
  const wchar_t *keys[] = {L"cpu", L"gpu", L"ram", L"disk"};
  do {
    wchar_t *next = wcschr(str, ',');
    if (next)
      *next++ = 0;
    int job = number(str, 1, N);
    if (job > 0)
      plan.tests[job - 1] = true;
    else {
      int k = 0;
      while (k < 4 && wcscmp(str, keys[k]))
        k++;
      if (k == 4)
        return false;
      for (int j = beginAt[k]; j < beginAt[k + 1]; ++j)
        plan.tests[j] = true;
    }
    str = next;
  } while (str);
  return true;
}
static int cli(int argc, wchar_t **argv) {
  if (argc == 2 && !wcscmp(argv[1], L"--version")) {
    puts("Pulse 4.0.0 | suite method 4");
    return 0;
  }
  if (argc == 2 && !wcscmp(argv[1], L"--help")) {
    puts("Pulse 4.0 --run [--profile quick|standard|extended|custom|legacy] [--tests "
         "cpu,gpu,ram,disk or 1..12]\n"
         "  [--samples N] [--seconds N] [--threads N] [--memory MiB] [--memory-threads N]\n"
         "  [--queue-depth N] [--file-mib N] [--folder DIR] [--gpu N] [--anonymous] [--output "
         "NEW_FILE]\n"
         "Default suite includes temporary disk writes. See docs/CLI.md.");
    return 0;
  }
  if (argc < 2 || wcscmp(argv[1], L"--run"))
    return 2;
  const wchar_t *output = nullptr;
  bool anon = false, custom = false;
  int profile = 1;
  for (int i = 2; i < argc; i++) {
    if (!wcscmp(argv[i], L"--anonymous"))
      continue;
    if (i + 1 >= argc)
      return 2;
    if (!wcscmp(argv[i], L"--profile")) {
      profile = 0;
      while (profile < 5 && _wcsicmp(argv[i + 1], profiles[profile]))
        profile++;
      if (profile == 5)
        return 2;
    }
    i++;
  }
  plan = preset(profile, sys.workers);
  for (int i = 2; i < argc; i++) {
    const auto key = argv[i];
    if (!wcscmp(key, L"--anonymous")) {
      anon = true;
      continue;
    }
    const auto v = argv[++i];
    if (!wcscmp(key, L"--profile"))
      continue;
    if (!wcscmp(key, L"--output")) {
      if (formatOf(v) < 0 || GetFileAttributesW(v) != INVALID_FILE_ATTRIBUTES)
        return 2;
      output = v;
      continue;
    }
    if (!wcscmp(key, L"--tests")) {
      if (!testList(v))
        return 2;
      continue;
    }
    if (!wcscmp(key, L"--gpu")) {
      int k = number(v, 0, gpuCount - 1);
      if (k < 0)
        return 2;
      chooseGpu(k);
      continue;
    }
    if (!wcscmp(key, L"--folder")) {
      if (wcslen(v) < 3 || wcslen(v) > MAX_PATH - 50 || v[1] != ':' || v[2] != '\\')
        return 2;
      wchar_t root[] = {v[0], ':', '\\', 0};
      if (GetDriveTypeW(root) == DRIVE_REMOTE)
        return 2;
      DWORD attr = GetFileAttributesW(v);
      if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY))
        return 2;
      copyText(sys.location, v);
      if (v[wcslen(v) - 1] != '\\')
        wcscat(sys.location, L"\\");
      checkVolume();
      continue;
    }
    custom = true;
    if (!wcscmp(key, L"--seconds")) {
      wchar_t *end;
      double sec = wcstod(v, &end);
      if (*end || !(sec >= .1 && sec <= 30))
        return 2;
      plan.seconds = sec;
    } else if (!wcscmp(key, L"--file-mib")) {
      int size = number(v, 4, 4096);
      if (size % 4)
        return 2;
      plan.blocks = size / 4;
    } else {
      struct Opt {
        const wchar_t *key;
        int *dest;
        int max;
      };
      Opt opts[] = {{L"--samples", &plan.passes, 9},
                    {L"--threads", &plan.threads, sys.workers},
                    {L"--memory", &plan.memoryMiB, 4096},
                    {L"--memory-threads", &plan.memoryThreads, 32},
                    {L"--queue-depth", &plan.queueDepth, 32}};
      bool found = false;
      for (const auto &o : opts)
        if (!wcscmp(o.key, key)) {
          int n = number(v, 1, o.max);
          if (n < 0)
            return 2;
          *o.dest = n;
          found = true;
        }
      if (!found)
        return 2;
    }
  }
  if (custom)
    plan.profile = 3;
  SetConsoleCtrlHandler(interruptSuite, TRUE);
  beginSuite();
  runSuite(suiteEvent);
  if (stopped())
    return 130;
  if (!library::valid(pending))
    return 3;
  if (output && !exportEntry(output, pending, formatOf(output), anon, false))
    return 4;
  if (GetStdHandle(STD_OUTPUT_HANDLE) && !printJSON(stdout, pending, anon))
    return 4;
  return missing ? 3 : 0;
}
