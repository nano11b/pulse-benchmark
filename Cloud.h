// Cloud IPC uses anonymous pipes. No benchmark data passes through files or
// command-line arguments. The signed single-file update includes its helper.
static wchar_t helperPath[MAX_PATH];
static bool prepareHelper() {
  HRSRC resource = FindResourceW(NULL, MAKEINTRESOURCEW(101), RT_RCDATA);
  if (!resource)
    return false;
  DWORD size = SizeofResource(NULL, resource);
  const void *data = LockResource(LoadResource(NULL, resource));
  wchar_t dir[MAX_PATH] = {};
  if (!data || !size ||
      FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, NULL, 0, dir)) ||
      wcslen(dir) > MAX_PATH - 60)
    return false;
  wcscat(dir, L"\\PulseBench");
  CreateDirectoryW(dir, NULL);
  fmt(helperPath, MAX_PATH, L"%ls\\pulse-cloud-4.0.0.exe", dir);
  HANDLE file =
      CreateFileW(helperPath, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
  if (file != INVALID_HANDLE_VALUE) {
    DWORD written = 0;
    bool ok = WriteFile(file, data, size, &written, NULL) && written == size;
    CloseHandle(file);
    if (!ok)
      DeleteFileW(helperPath);
    return ok;
  }
  // Refuse to run a different program found at the extraction path.
  file = CreateFileW(helperPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
  if (file == INVALID_HANDLE_VALUE)
    return false;
  HANDLE mapping = GetFileSize(file, NULL) == size
                       ? CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL)
                       : NULL;
  auto bytes = mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0) : NULL;
  bool ok = bytes && !memcmp(data, bytes, size);
  if (bytes)
    UnmapViewOfFile(bytes);
  if (mapping)
    CloseHandle(mapping);
  CloseHandle(file);
  return ok;
}

struct Pipe {
  HANDLE r = NULL, w = NULL;
  bool create(bool input) {
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    return CreatePipe(&r, &w, &sa, 131072) &&
           SetHandleInformation(input ? w : r, HANDLE_FLAG_INHERIT, 0);
  }
  ~Pipe() {
    if (r)
      CloseHandle(r);
    if (w)
      CloseHandle(w);
  }
};

static bool helperReady, cloudOn;
static int syncing;
static wchar_t cloudNotice[144] = L"Encrypted Cloudflare saving is off.";
static bool helper(const wchar_t *command, const void *input = NULL, DWORD n = 0,
                   void *output = NULL, DWORD capacity = 0, DWORD *used = NULL) {
  if (!helperReady)
    return false;
  Pipe in, out;
  if (!in.create(true) || !out.create(false))
    return false;
  STARTUPINFOW si = {};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = in.r;
  si.hStdOutput = out.w;
  si.hStdError = out.w;
  PROCESS_INFORMATION pi = {};
  wchar_t args[MAX_PATH + 128];
  fmt(args, MAX_PATH + 128, L"\"%ls\" %ls", helperPath, command);
  if (!CreateProcessW(helperPath, args, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
    return false;
  CloseHandle(pi.hThread);
  CloseHandle(in.r);
  in.r = NULL;
  CloseHandle(out.w);
  out.w = NULL;
  DWORD sent = 0, code = 1;
  bool ok = !n || (WriteFile(in.w, input, n, &sent, NULL) && sent == n);
  CloseHandle(in.w);
  in.w = NULL;
  if (WaitForSingleObject(pi.hProcess, 20000) != WAIT_OBJECT_0) {
    TerminateProcess(pi.hProcess, 1);
    ok = false;
  }
  ok = ok && GetExitCodeProcess(pi.hProcess, &code) && code == 0;
  CloseHandle(pi.hProcess);
  if (ok && output) {
    DWORD count = 0;
    while (count < capacity) {
      DWORD got = 0;
      if (!ReadFile(out.r, (BYTE *)output + count, capacity - count, &got, NULL) || !got)
        break;
      count += got;
    }
    *used = count;
  }
  return ok;
}
static void healthWindow() {
  wchar_t args[MAX_PATH + 64];
  fmt(args, MAX_PATH + 64, L"\"%ls\" health-window", helperPath);
  STARTUPINFOW si = {};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi = {};
  if (helperReady &&
      CreateProcessW(helperPath, args, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  } else
    MessageBox(win, L"Could not start SMART tools.", L"Pulse", MB_ICONERROR);
}
static constexpr UINT CLOUD_DONE = WM_APP + 8;
struct CloudJob {
  const wchar_t *command;
  DWORD size;
  bool restore, ok;
  BYTE input[6000];
  BYTE items[120000];
};
static unsigned __stdcall cloudThread(void *p) {
  auto j = (CloudJob *)p;
  if (j->restore) {
    j->ok = helper(j->command, NULL, 0, j->items, sizeof(j->items), &j->size);
  } else
    j->ok = helper(j->command, j->input, j->size);
  if (!PostMessageW(win, CLOUD_DONE, 0, (LPARAM)j))
    free(j);
  return 0;
}
static void startCloud(const wchar_t *cmd, const void *data = NULL, DWORD size = 0) {
  if (!cloudOn || size > 6000)
    return;
  auto j = (CloudJob *)calloc(1, sizeof(CloudJob));
  if (!j)
    return;
  j->command = cmd;
  j->restore = !data;
  j->size = size;
  if (data)
    memcpy(j->input, data, size);
  HANDLE h = (HANDLE)_beginthreadex(NULL, 0, cloudThread, j, 0, NULL);
  if (!h) {
    free(j);
    copyText(cloudNotice, L"Cloudflare unavailable. Could not sync.");
    return;
  }
  CloseHandle(h);
  syncing++;
  copyText(cloudNotice, data ? L"Saving to Cloudflare…" : L"Restoring encrypted history…");
}
static void cloudFinished(CloudJob *j) {
  syncing--;
  if (j->ok && j->restore) {
    DWORD pos = 0;
    bool legacy = !wcscmp(j->command, L"recall suite");
    while (pos < j->size && runs < 200) {
      Entry e = {};
      if (legacy) {
        library::LegacyEntry old;
        if (j->size - pos < sizeof(old))
          break;
        memcpy(&old, j->items + pos, sizeof(old));
        pos += sizeof(old);
        if (!library::upgrade(old, e))
          continue;
      } else {
        DWORD len;
        if (j->size - pos < 4)
          break;
        memcpy(&len, j->items + pos, 4);
        pos += 4;
        if (!len || len > j->size - pos)
          break;
        bool good = library::decode(e, j->items + pos, (int)len);
        pos += len;
        if (!good)
          continue;
      }
      bool duplicate = false;
      for (int i = 0; i < runs; i++)
        if (sameRun(e, history[i]))
          duplicate = true;
      if (!duplicate)
        history[runs++] = e;
    }
    if (!legacy && cloudOn)
      startCloud(L"recall suite");
    else
      copyText(cloudNotice, L"Encrypted history loaded.");
  } else if (j->ok)
    copyText(cloudNotice, L"Saved to Cloudflare. Automatic saving is on.");
  else {
    copyText(cloudNotice, j->restore ? L"History unavailable. Check your connection and refresh."
                                     : L"Cloudflare save failed. Check your connection.");
    if (!j->restore)
      MessageBox(win, cloudNotice, L"Pulse", MB_ICONWARNING);
  }
  free(j);
}
static void initCloud() {
  helperReady = prepareHelper();
  char state[8] = {};
  DWORD length = 0;
  if (!helper(L"autosave status", NULL, 0, state, sizeof(state), &length)) {
    copyText(cloudNotice, L"Cloud helper unavailable.");
    return;
  }
  cloudOn = length == 2 && !memcmp(state, "on", 2);
  if (cloudOn)
    startCloud(L"recall suite4");
}
static void toggleCloud() {
  if (!helperReady) {
    MessageBox(win, L"Cannot open the bundled helper. Check your local application folder.",
               L"Pulse", MB_ICONERROR);
    return;
  }
  const wchar_t *description =
      cloudOn
          ? L"Stop automatic saving? Local settings will stay unchanged. This keeps existing "
            L"Cloudflare history."
          : L"Automatically save future completed runs to Pulse on Cloudflare?\n\nSuite "
            L"measurements, hardware details and Orbit and stress summaries are encrypted on this "
            L"PC. Cloudflare keeps the last 20 per type. Your key and preference are stored "
            L"here. Nothing is posted to a leaderboard. You can turn this off at any time.";
  if (MessageBox(win, description, L"Pulse   /   Cloudflare auto-save",
                 MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
    return;
  if (!helper(cloudOn ? L"autosave off" : L"autosave on")) {
    MessageBox(win, L"Could not change the setting. No changes were applied.", L"Pulse",
               MB_ICONERROR);
    return;
  }
  cloudOn = !cloudOn;
  if (cloudOn)
    startCloud(L"recall suite4");
  else
    copyText(cloudNotice, L"Cloudflare auto-save off. Local settings unchanged.");
}
static void saveExtras(bool orbitTest) {
  if (!cloudOn)
    return;
  SYSTEMTIME t;
  GetLocalTime(&t);
  char json[512], stamp[32];
  snprintf(stamp, sizeof(stamp), "%04u-%02u-%02uT%02u:%02u:%02u", t.wYear, t.wMonth, t.wDay,
           t.wHour, t.wMinute, t.wSecond);
  if (orbitTest) {
    if (!hasScene)
      return;
    snprintf(json, sizeof(json),
             "{\"time\":\"%s\",\"height\":%d,\"frames\":%d,\"fps\":%.4f,\"low\":%.4f,\"p99\":%.4f}",
             stamp, scene.height, scene.frames, scene.fps, scene.low, scene.slow);
  } else {
    if (!load.n || !load.outcome || load.outcome == 2)
      return;
    const wchar_t *states[] = {L"incomplete", L"completed",    L"cancelled",
                               L"failed",     L"thermal stop", L"sensor lost"};
    auto &row = load.rows[load.n - 1];
    snprintf(json, sizeof(json),
             "{\"time\":\"%s\",\"mode\":\"%ls\",\"result\":\"%ls\",\"seconds\":%.3f,\"limit\":%d,"
             "\"cpu\":%ld,\"ram\":%ld,\"gpu\":%ld}",
             stamp, modes[load.mode], states[load.outcome], row.elapsed, load.limit, row.count[0],
             row.count[1], row.count[2]);
  }
  startCloud(orbitTest ? L"store orbit" : L"store stress", json, (DWORD)strlen(json));
}

static void syncSuite(const Entry &e) {
  if (!cloudOn)
    return;
  BYTE buf[6000] = {'P', 'L', 'S', '4'};
  int size = 5996;
  if (library::encode(e, buf + 4, size) && size <= 5996)
    startCloud(L"store suite4", buf, size + 4);
  else
    copyText(cloudNotice, L"Could not encode this run.");
}
