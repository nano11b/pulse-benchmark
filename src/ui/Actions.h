#pragma once
namespace ui {
static HWND editor;
static int editing;
static wchar_t prompt[160], tempFolder[MAX_PATH];
static ULONGLONG changed;
static void refresh() { InvalidateRect(win, NULL, FALSE); }
static void navigate(int dest) {
  page = dest;
  focus = hover = -1;
  hintOn = false;
  inventory = false;
  armed = false;
  changed = GetTickCount64();
  refresh();
}
static int menu(int id, const wchar_t *const *values, int n, int active = -1) {
  HMENU m = CreatePopupMenu();
  if (!m)
    return -1;
  for (int i = 0; i < n; i++)
    AppendMenuW(m, MF_STRING | (i == active ? MF_CHECKED : 0), i + 1, values[i]);
  Hit *a = find(id);
  POINT p = {px(a ? a->x : L), px(a ? a->y + a->h : 110)};
  ClientToScreen(win, &p);
  int k = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, win, NULL);
  DestroyMenu(m);
  return k - 1;
}
static void locateEdit() {
  if (!editor)
    return;
  SendMessageW(editor, WM_SETFONT, (WPARAM)font(16, false), TRUE);
  MoveWindow(editor, px(W / 2 - 205), px(H / 2 - 18), px(410), px(32), TRUE);
}
static void edit(int id, const wchar_t *title, const wchar_t *value, int n) {
  editor = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", value, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                           0, 0, 0, 0, win, NULL, GetModuleHandle(NULL), NULL);
  if (!editor)
    return;
  editing = id;
  copyText(prompt, title);
  focus = -1;
  locateEdit();
  SendMessageW(editor, EM_SETLIMITTEXT, n, 0);
  SendMessageW(editor, EM_SETSEL, 0, -1);
  SetFocus(editor);
}
static void editBox() {
  nh = 0;
  int x = W / 2 - 230, y = H / 2 - 84;
  box(x - 5, y - 5, 470, 178, c.line, 13);
  panel(x, y, 460, 168);
  txt(x + 24, y + 15, 416, 36, prompt, 16, c.ink, true);
  button(EditCancel, x + 208, y + 112, 108, L"Cancel");
  button(EditOK, x + 326, y + 112, 110, L"Apply", 1);
}
static void finishEdit(bool apply) {
  wchar_t buf[240] = {};
  GetWindowTextW(editor, buf, 240);
  if (apply) {
    if (editing == Search) {
      copyText(query, buf);
      offset = 0;
    }
    if (editing == CustomSize) {
      auto p = wcschr(buf, 'x');
      if (!p)
        p = wcschr(buf, 'X');
      if (p)
        *p++ = 0;
      int x = number(buf, 320, 7680), y = p ? number(p, 240, 4320) : -1;
      if (x < 0 || y < 0) {
        alert(L"Enter width x height without spaces, for example 1600x900.");
        return;
      }
      widths[4] = x;
      heights[4] = y;
      resolution = 4;
    }
    if (editing == Reference) {
      if (!*buf) {
        alert(L"Enter a reference name.");
        return;
      }
      int i = 0;
      while (i < refCount && _wcsicmp(buf, refs[i].name))
        i++;
      if (i == 16) {
        alert(L"Remove a reference first. Pulse keeps up to 16.");
        return;
      }
      if (i < refCount && MessageBoxW(win, L"Replace this named reference?", L"Pulse",
                                      MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;
      Entry old = refs[i];
      refs[i] = current;
      copyText(refs[i].name, buf);
      int n = refCount + (i == refCount);
      if (!library::saveReferences(refs, n)) {
        refs[i] = old;
        alert(library::status());
        return;
      }
      refCount = n;
      refIndex = i;
    }
    if (editing == RunName || editing == Notes) {
      if (editing == RunName)
        copyText(current.name, buf);
      else
        copyText(current.notes, buf);
      if (viewIndex >= 0)
        history[viewIndex] = current;
      saveRuns();
    }
    if (editing >= Param && editing < Param + 7) {
      int k = editing - Param;
      int high[] = {9, 30, sys.workers, 4096, 32, 32, 4096};
      int *dest[] = {&plan.passes,        nullptr,          &plan.threads, &plan.memoryMiB,
                     &plan.memoryThreads, &plan.queueDepth, &plan.blocks};
      if (k == 1) {
        wchar_t *end;
        double sec = wcstod(buf, &end);
        if (*end || !(sec >= .1 && sec <= 30)) {
          alert(prompt);
          return;
        }
        plan.seconds = sec;
      } else {
        int n = number(buf, 1, high[k]);
        if (n < 1 || (k == 6 && n % 4)) {
          alert(prompt);
          return;
        }
        *dest[k] = k == 6 ? n / 4 : n;
      }
      customize();
    }
  }
  DestroyWindow(editor);
  editor = NULL;
  SetFocus(win);
  refresh();
}
static void fileDialog(int id) {
  wchar_t path[MAX_PATH] = {};
  OPENFILENAMEW f = {};
  f.lStructSize = sizeof(f);
  f.hwndOwner = win;
  f.lpstrFile = path;
  f.nMaxFile = MAX_PATH;
  f.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
  if (id == Import) {
    f.lpstrFilter = L"Pulse results (*.json, *.csv)\0*.json;*.csv\0";
    f.Flags |= OFN_FILEMUSTEXIST;
    Entry e = {};
    if (GetOpenFileNameW(&f)) {
      if (!importEntry(path, e)) {
        alert(reportError());
        return;
      }
      remember(e);
      if (page != Compare)
        navigate(Results);
    }
    return;
  }
  f.lpstrFilter =
      id == Export
          ? L"Pulse JSON\0*.json\0CSV table\0*.csv\0Offline report\0*.html\0PNG image\0*.png\0"
          : L"CSV table\0*.csv\0";
  f.lpstrDefExt = id == Export ? L"json" : L"csv";
  if (!GetSaveFileNameW(&f))
    return;
  int kind = formatOf(path);
  if (kind < 0 || (id != Export && kind)) {
    alert(L"Choose a supported file extension.");
    return;
  }
  if (id == Export) {
    if (!exportEntry(path, current, kind, anonymous))
      alert(reportError());
  } else if (id == SceneCSV      ? !exportScene(path)
             : id == SaveMonitor ? !exportMonitor(path)
                                 : !exportStress(path))
    alert(L"Could not save. Choose a new, writable file name.");
}
static void clipboard() {
  wchar_t buf[4096] = {};
  fmt(buf, 4096, L"Pulse Benchmark 4.0   ·   Method %d   ·   %ls\r\n", current.method,
      profiles[current.config.profile]);
  if (!anonymous)
    wcscat(buf, str(L"%ls\r\n%ls\r\n", current.processor, current.gpu));
  for (int i = 0; i < N; i++)
    if (current.score[i])
      wcscat(buf, str(L"%ls  /  %ls    %.3f %ls\r\n", groups[groupOf(i)], jobs[i], current.score[i],
                      units[i]));
  size_t len = (wcslen(buf) + 1) * sizeof(wchar_t);
  HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, len);
  void *p = m ? GlobalLock(m) : NULL;
  if (p) {
    memcpy(p, buf, len);
    GlobalUnlock(m);
    if (OpenClipboard(win)) {
      EmptyClipboard();
      bool ok = SetClipboardData(CF_UNICODETEXT, m) != NULL;
      CloseClipboard();
      if (ok)
        return;
    }
  }
  if (m)
    GlobalFree(m);
  alert(L"Could not copy the measurements.");
}
static void action(int id) {
  if (id < 0)
    return;
  hintOn = false;
  hover = -1;
  if (editor) {
    if (id == EditOK || id == EditCancel)
      finishEdit(id == EditOK);
    return;
  }
  if (id != StartStress)
    armed = false;
  if (id < 10) {
    navigate(id);
    return;
  }
  if (id >= Rows && id < Rows + 6) {
    if (offset + id - Rows < shown)
      selectRun(visible[offset + id - Rows]);
    refresh();
    return;
  }
  if (id >= 190 || id == CoreView || id == Metric || id == Interval || id == Range ||
      (id >= Mode && id <= Limit)) {
    healthAction(id);
    refresh();
    return;
  }
  if (id >= Stats || id == Details) {
    resultAction(id);
    refresh();
    return;
  }
  if (id == Start && busy) {
    InterlockedExchange(&cancel, 1);
    refresh();
    return;
  }
  if (id == Detail) {
    inventory = !inventory;
    refresh();
    return;
  }
  if (id == Back) {
    navigate(testing ? Stress : rendering ? Orbit : Suite);
    return;
  }
  if (id == HistoryResults) {
    if (page == Home)
      selectRun(0);
    navigate(Results);
    return;
  }
  if (busy && id != Search && id != Previous && id != Next && id != Sort && id != Filter &&
      id != Trend && id != PickRun && id != PickThird && id != PickRef)
    return;
  int k;
  if (id >= Group && id < Group + 4) {
    int g = id - Group;
    bool all = true;
    for (int i = beginAt[g]; i < beginAt[g + 1]; i++)
      all &= selected(plan, i);
    plan.enabled[g] = true;
    for (int i = beginAt[g]; i < beginAt[g + 1]; i++)
      plan.tests[i] = !all;
    customize();
  } else if (id >= Tests && id < Tests + N) {
    int i = id - Tests;
    plan.tests[i] = !selected(plan, i);
    plan.enabled[groupOf(i)] = true;
    customize();
  } else if (id >= Param && id < Param + 7) {
    const wchar_t *prompts[] = {L"Samples per test (1–9)",
                                L"Seconds per timed sample (0.1–30)",
                                str(L"CPU threads (1–%d)", sys.workers),
                                L"Working set in MiB (1–4096)",
                                L"Memory threads (1–32)",
                                L"Random I/O queue depth (1–32)",
                                L"File MiB (4–4096, multiples of 4)"};
    int data[] = {
        plan.passes,    0, plan.threads, plan.memoryMiB, plan.memoryThreads, plan.queueDepth,
        plan.blocks * 4};
    k = id - Param;
    edit(id, prompts[k], k == 1 ? str(L"%g", plan.seconds) : str(L"%d", data[k]), 10);
  } else
    switch (id) {
    case Start:
      navigate(Suite);
      launch();
      break;
    case RunAgain:
      if (current.config.threads > sys.workers && current.config.profile == 3) {
        alert(L"The stored thread count exceeds this PC's capacity.");
        break;
      }
      if (MessageBoxW(
              win,
              str(L"Repeat on the current adapter and folder? Up to %.1f MiB of temporary writes.",
                  (4. + 1. / 64) * current.config.blocks * current.passes),
              L"Pulse", MB_YESNO | MB_DEFBUTTON2) != IDYES)
        break;
      plan = current.config;
      if (plan.profile != 3)
        plan.threads = sys.workers;
      navigate(Suite);
      launch();
      break;
    case Profile:
      k = menu(id, profiles, 5, plan.profile);
      if (k >= 0) {
        setProfile(k);
        savePrefs();
      }
      break;
    case Gpu: {
      if (!gpuCount) {
        alert(L"No supported graphics adapter.");
        break;
      }
      const wchar_t *names[32];
      for (int i = 0; i < gpuCount; i++)
        names[i] = adapterNames[i];
      k = menu(id, names, gpuCount, gpuIndex);
      if (k >= 0)
        chooseGpu(k);
      break;
    }
    case Folder:
      chooseFolder();
      break;
    case SaveFolder:
      chooseFolder();
      copyText(prefs.folder, sys.location);
      savePrefs();
      break;
    case Health:
      healthWindow();
      break;
    case StartOrbit:
      startScene();
      break;
    case StartStress:
      startLoad();
      break;
    case Resolution: {
      const wchar_t *labels[] = {L"1280 × 720", L"1920 × 1080", L"2560 × 1440", L"3840 × 2160"};
      k = menu(id, labels, 4, resolution);
      if (k >= 0)
        resolution = k;
      break;
    }
    case CustomSize:
      edit(id, L"Resolution (320x240 to 7680x4320)", str(L"%dx%d", widths[4], heights[4]), 12);
      break;
    case Quality:
      quality = (quality + 1) % 3;
      break;
    case Full:
      fullscreen = !fullscreen;
      break;
    case SaveStress:
    case SaveMonitor:
    case SceneCSV:
    case Import:
    case Export:
      fileDialog(id);
      break;
    case Clip:
      clipboard();
      break;
    case Anon:
      anonymous = !anonymous;
      break;
    case Star:
      current.favorite = !current.favorite;
      if (viewIndex >= 0)
        history[viewIndex] = current;
      saveRuns();
      break;
    case Notes:
      edit(id, L"Run notes", current.notes, 199);
      break;
    case RunName:
      edit(id, L"Run name", current.name, 63);
      break;
    case Reference:
      edit(id, L"Reference name   ·   saves a local copy", entryName(current), 63);
      break;
    case ForgetRef:
      if (refIndex >= 0 && MessageBoxW(win, L"Remove this reference? This keeps the original run.",
                                       L"Pulse", MB_YESNO | MB_DEFBUTTON2) == IDYES) {
        Entry tmp = refs[refIndex];
        int n = refCount - 1;
        refs[refIndex] = refs[n];
        if (library::saveReferences(refs, n)) {
          refCount = n;
          refIndex = n - 1;
        } else {
          refs[refIndex] = tmp;
          alert(library::status());
        }
      }
      break;
    case PickRef: {
      if (!refCount) {
        alert(L"Use Save reference to add a measured baseline.");
        break;
      }
      const wchar_t *names[16];
      for (int i = 0; i < refCount; i++)
        names[i] = refs[i].name;
      k = menu(id, names, refCount, refIndex);
      if (k >= 0)
        refIndex = k;
      break;
    }
    case PickRun:
    case PickThird: {
      if (!runs) {
        alert(L"No results yet. Import a run or start a benchmark.");
        break;
      }
      const wchar_t *names[201];
      for (int i = 0; i < runs; i++)
        names[i] = entryName(history[i]);
      names[runs] = L"Remove third column";
      k = menu(id, names, runs + (id == PickThird), id == PickThird ? third : viewIndex);
      if (k >= 0) {
        if (id == PickThird)
          third = k == runs ? -1 : k;
        else
          selectRun(k);
      }
      break;
    }
    case Search:
      edit(id, L"Search history   ·   clear to show all", query, 63);
      break;
    case Sort:
      sortBy = (sortBy + 1) % 3;
      offset = 0;
      break;
    case Filter: {
      const wchar_t *values[] = {L"All runs", L"Favorites", profiles[0], profiles[1],
                                 profiles[2], profiles[3],  profiles[4]};
      k = menu(id, values, 7, filterBy);
      if (k >= 0) {
        offset = 0;
        filterBy = k;
      }
      break;
    }
    case Next:
      offset += 6;
      break;
    case Previous:
      offset = offset >= 6 ? offset - 6 : 0;
      break;
    case Trend:
      k = menu(id, jobs, N, trendIndex);
      if (k >= 0)
        trendIndex = k;
      break;
    case Theme:
      prefs.theme = (prefs.theme + 1) % 3;
      colors();
      savePrefs();
      break;
    case Sound:
      prefs.sound = !prefs.sound;
      savePrefs();
      break;
    case Motion:
      prefs.reducedMotion = !prefs.reducedMotion;
      savePrefs();
      break;
    case Local:
      if (!prefs.localHistory &&
          MessageBoxW(win,
                      L"Save current and future suite history, including imported and restored "
                      L"runs, in your local Windows profile?",
                      L"Local history", MB_YESNO | MB_DEFBUTTON2) != IDYES)
        break;
      prefs.localHistory = !prefs.localHistory;
      savePrefs();
      saveRuns();
      break;
    case Retention: {
      const wchar_t *items[] = {L"20", L"50", L"100", L"200"};
      k = menu(id, items, 4);
      if (k >= 0) {
        prefs.retention = _wtoi(items[k]);
        savePrefs();
      }
      break;
    }
    case Reset:
      prefs = Settings{};
      prefs.custom = preset(3, sys.workers);
      setProfile(1);
      copyText(sys.location, tempFolder);
      checkVolume();
      colors();
      savePrefs();
      break;
    case Sync:
      if (cloudOn && !syncing)
        startCloud(L"recall suite4");
      break;
    case Cloud:
      if (!syncing)
        toggleCloud();
      break;
    }
  refresh();
}
} // namespace ui
