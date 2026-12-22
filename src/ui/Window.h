#pragma once
namespace ui {
static int dpi = 96;
static UINT deviceDpi(HWND window) {
  auto get =
      (UINT(WINAPI *)(HWND))GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
  if (window && get)
    return get(window);
  auto screen = GetDC(NULL);
  int val = GetDeviceCaps(screen, LOGPIXELSX);
  ReleaseDC(NULL, screen);
  return val;
}
static bool animate;
static void paint() {
  PAINTSTRUCT ps;
  auto display = BeginPaint(win, &ps);
  RECT r;
  GetClientRect(win, &r);
  int w = r.right, h = r.bottom;
  if (!w || !h) {
    EndPaint(win, &ps);
    return;
  }
  dc = CreateCompatibleDC(display);
  auto bmp = CreateCompatibleBitmap(display, w, h);
  if (!dc || !bmp) {
    if (dc)
      DeleteDC(dc);
    if (bmp)
      DeleteObject(bmp);
    EndPaint(win, &ps);
    return;
  }
  auto old = SelectObject(dc, bmp);
  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, GetStockObject(DC_BRUSH));
  SelectObject(dc, GetStockObject(DC_PEN));
  SetDCBrushColor(dc, c.bg);
  FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
  nh = 0;
  nav();
  switch (page) {
  case Home:
    homePage();
    break;
  case Suite:
    suitePage();
    break;
  case Orbit:
    orbitPage();
    break;
  case Stress:
    stressPage();
    break;
  case Monitor:
    monitorPage();
    break;
  case Results:
    resultsPage();
    break;
  case History:
    historyPage();
    break;
  case Compare:
    comparePage();
    break;
  case Options:
    settingsPage();
    break;
  case About:
    aboutPage();
    break;
  }
  if (editor)
    editBox();
  else if (hintOn && !busy) {
    Hit *a = find(hover);
    if (a && *a->hint) {
      RECT rect = {0, 0, px(330), 0};
      SelectObject(dc, font(14, false));
      DrawTextW(dc, a->hint, -1, &rect, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
      int tw = (int)(rect.right / scale) + 28, th = (int)(rect.bottom / scale) + 22;
      int x = (int)fmax(6, fmin(a->x + 10, W - tw - 8)), y = a->y + a->h + 7;
      if (y + th > H)
        y = a->y - th - 7;
      box(x, y, tw, th, c.raised, 6, c.muted);
      rect = {px(x + 12), px(y + 10), px(x + tw - 10), px(y + th - 7)};
      SetTextColor(dc, c.ink);
      DrawTextW(dc, a->hint, -1, &rect, DT_WORDBREAK | DT_NOPREFIX);
    }
  }
  BitBlt(display, 0, 0, w, h, dc, 0, 0, SRCCOPY);
  ULONGLONG age = GetTickCount64() - changed;
  if (animate && !prefs.reducedMotion && !high && !busy && !editor && age < 125) {
    int off = px(8 * (1 - age / 125.));
    if (off)
      BitBlt(display, px(196), off, w - px(196), h - off, dc, px(196), 0, SRCCOPY);
    SetTimer(win, 3, 18, NULL);
  } else
    KillTimer(win, 3);
  SelectObject(dc, old);
  DeleteObject(bmp);
  DeleteDC(dc);
  dc = NULL;
  EndPaint(win, &ps);
}
static void resize(int width, int height) {
  if (!width || !height)
    return;
  double fit = fmin(width / 1160., height / 754.);
  double next = fmin(fit, fmax(dpi / 96., fit * .9));
  if (next != scale) {
    clearFonts();
    scale = next;
  }
  W = (int)round(width / scale);
  H = (int)round(height / scale);
  R = W - 32;
  M = R - L;
  locateEdit();
  refresh();
}
static void afterRun() {
  if (closing && !syncing) {
    DestroyWindow(win);
    return;
  }
  if (prefs.sound && !closing)
    MessageBeep(MB_OK);
  refresh();
}
static void key(UINT k, bool repeat) {
  if (editor) {
    if (k == VK_ESCAPE || k == VK_RETURN)
      finishEdit(k == VK_RETURN);
    return;
  }
  if (k == VK_TAB && nh) {
    int i = 0;
    while (i < nh && hits[i].id != focus)
      i++;
    int d = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
    focus = hits[i == nh ? (d > 0 ? 0 : nh - 1) : (i + nh + d) % nh].id;
    hintOn = false;
    refresh();
  } else if (k == VK_ESCAPE) {
    if (busy)
      action(Start);
    else {
      armed = false;
      focus = -1;
      refresh();
    }
  } else if (!repeat) {
    if ((k == VK_RETURN || k == VK_SPACE) && find(focus))
      action(focus);
    if (k == VK_F5 && !busy)
      action(Start);
    if (k >= '1' && k <= '9' && GetKeyState(VK_CONTROL) < 0)
      navigate(k - '1');
  }
}
static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM a, LPARAM b) {
  switch (msg) {
  case WM_CREATE:
    win = w;
    dpi = deviceDpi(w);
    return 0;
  case WM_GETMINMAXINFO: {
    auto m = (MINMAXINFO *)b;
    m->ptMinTrackSize = {900, 630};
    return 0;
  }
  case WM_SIZE:
    resize(LOWORD(b), HIWORD(b));
    return 0;
  case WM_DPICHANGED: {
    dpi = HIWORD(a);
    auto r = (RECT *)b;
    SetWindowPos(w, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                 SWP_NOACTIVATE | SWP_NOZORDER);
    return 0;
  }
  case WM_SETTINGCHANGE:
  case WM_THEMECHANGED:
    colors();
    refresh();
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT:
    paint();
    return 0;
  case WM_MOUSELEAVE:
    hover = -1;
    hintOn = false;
    refresh();
    return 0;
  case WM_MOUSEMOVE:
  case WM_LBUTTONUP: {
    int id = hitAt((int)((short)LOWORD(b) / scale), (int)((short)HIWORD(b) / scale));
    if (msg == WM_LBUTTONUP) {
      focus = -1;
      action(id);
    } else {
      if (id != hover) {
        hover = id;
        hoveredAt = GetTickCount();
        hintOn = false;
        refresh();
        TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
      }
      SetCursor(LoadCursor(NULL, id >= 0 ? IDC_HAND : IDC_ARROW));
    }
    return 0;
  }
  case WM_KEYDOWN:
    key((UINT)a, (b & (1 << 30)) != 0);
    return 0;
  case WM_TIMER: {
    if (a == 3) {
      refresh();
      return 0;
    }
    if (a == 2) {
      if (!busy && hover >= 0 && !hintOn && GetTickCount() - hoveredAt > 750) {
        hintOn = true;
        refresh();
      }
      return 0;
    }
    static ULONGLONG last;
    monitorTick();
    if (GetTickCount64() - last >= (unsigned)prefs.intervalMs - 30) {
      sampleSystem();
      last = GetTickCount64();
    }
    if (page == Monitor || page == Home || page == Stress || busy)
      refresh();
    return 0;
  }
  case TEMPS:
    receiveSensors();
    if (page == Stress)
      refresh();
    return 0;
  case STEP:
  case RESULT:
  case DONE: {
    suiteEvent(msg, a, b);
    if (msg == DONE) {
      if (!stopped() && library::valid(pending)) {
        remember(pending);
        syncSuite(pending);
        if (!closing)
          navigate(Results);
      } else if (!stopped() && !closing) {
        alert(L"No valid measurements. Review the selected hardware, available memory and storage "
              L"folder.");
      }
      afterRun();
    } else if (page == Suite)
      refresh();
    return 0;
  }
  case CLOUD_DONE: {
    cloudFinished((CloudJob *)b);
    if (!hasCurrent && runs)
      selectRun(0);
    if (closing && !busy && !syncing)
      DestroyWindow(win);
    else
      refresh();
    return 0;
  }
  case STRESS_DONE:
    finishLoad();
    saveExtras(false);
    afterRun();
    return 0;
  case SCENE_DONE:
    busy = rendering = false;
    hasScene = a;
    saveExtras(true);
    afterRun();
    return 0;
  case WM_CLOSE:
    if (busy || syncing) {
      closing = true;
      if (busy)
        InterlockedExchange(&cancel, 1);
      return 0;
    }
    break;
  case WM_DESTROY:
    shutdownSensors();
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(w, msg, a, b);
}
static int CALLBACK installed(const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM) {
  face = L"Segoe UI Variable";
  return 0;
}
static int run(HINSTANCE h, int show) {
  library::load(history, runs, refs, refCount, prefs);
  if (runs)
    selectRun(0);
  refIndex = refCount - 1;
  setProfile(prefs.profile);
  copyText(tempFolder, sys.location);
  if (*prefs.folder && wcslen(prefs.folder) < MAX_PATH - 48 && prefs.folder[1] == ':' &&
      prefs.folder[wcslen(prefs.folder) - 1] == '\\') {
    copyText(sys.location, prefs.folder);
    checkVolume();
  }
  colors();
  BOOL animations = TRUE;
  SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
  animate = animations;
  HDC screen = GetDC(NULL);
  LOGFONTW lf = {};
  lf.lfCharSet = DEFAULT_CHARSET;
  wcscpy(lf.lfFaceName, L"Segoe UI Variable");
  EnumFontFamiliesExW(screen, &lf, installed, 0, 0);
  ReleaseDC(NULL, screen);
  WNDCLASSW wc = {};
  wc.hInstance = h;
  wc.lpszClassName = L"PulseTwo";
  wc.lpfnWndProc = proc;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = LoadIconW(h, MAKEINTRESOURCEW(1));
  if (!RegisterClassW(&wc))
    return 1;
  RECT work;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
  double s = deviceDpi(NULL) / 96.;
  int x = work.right - work.left, y = work.bottom - work.top;
  s = fmin(s, fmin((x - 28.) / 1160, (y - 70.) / 754));
  RECT r = {0, 0, (LONG)round(s * 1160), (LONG)round(s * 754)};
  AdjustWindowRect(&r, style, FALSE);
  int width = r.right - r.left, height = r.bottom - r.top;
  win = CreateWindowW(wc.lpszClassName, L"Pulse 4.0   /   PC Benchmark", style,
                      work.left + (x - width) / 2, work.top + (y - height) / 2, width, height, NULL,
                      NULL, h, NULL);
  if (!win)
    return 1;
  sampleSystem();
  ShowWindow(win, show);
  UpdateWindow(win);
  SetTimer(win, 1, 500, NULL);
  SetTimer(win, 2, 200, NULL);
  initCloud();
  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0) {
    if (editor && msg.hwnd == editor && msg.message == WM_KEYDOWN &&
        (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
      key((UINT)msg.wParam, false);
      continue;
    }
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
  clearFonts();
  return 0;
}
} // namespace ui
