#pragma once
// Coordinates are logical pixels. Cache fonts and paint to a single back buffer.
namespace ui {
static bool anonymous = true;
enum Page { Home, Suite, Orbit, Stress, Monitor, Results, History, Compare, Options, About };
enum Action {
  Start = 10,
  Profile,
  Gpu,
  Folder,
  Health,
  Detail,
  Resolution,
  Quality,
  Full,
  StartOrbit,
  StartStress,
  Mode,
  Duration,
  Intensity,
  Limit,
  SaveStress,
  SaveMonitor,
  Interval,
  Range,
  Metric,
  CoreView,
  Export,
  Import,
  Clip,
  Anon,
  RunName,
  Notes,
  Star,
  Reference,
  PickRef,
  PickRun,
  PickThird,
  ForgetRef,
  Details,
  Search,
  Sort,
  Filter,
  Next,
  Previous,
  Trend,
  Theme,
  Sound,
  Motion,
  Local,
  Retention,
  Reset,
  Sync,
  Cloud,
  SaveFolder,
  CustomSize,
  RunAgain,
  SceneCSV,
  HistoryResults,
  Back,
  EditOK,
  EditCancel,
  Param = 80,
  Tests = 100,
  Group = 120,
  Rows = 140,
  Stats = 160
};
static const wchar_t *titles[] = {L"Dashboard",  L"Benchmarks", L"3D Graphics", L"Stress Tests",
                                  L"Monitoring", L"Results",    L"History",     L"Compare",
                                  L"Settings",   L"About"};
static const wchar_t *intros[] = {L"System overview and benchmark readiness",
                                  L"Choose a workload and fine-tune the test parameters",
                                  L"Orbit   /   Eclipse      •      DirectX 12",
                                  L"Verify computation under sustained load",
                                  L"Live system activity and sensor statistics",
                                  L"Measurements, consistency and reference scores",
                                  L"Browse saved runs and track changes over time",
                                  L"Compare like-for-like results against a reference",
                                  L"Personalize Pulse and manage your data",
                                  L"Pulse Benchmark   /   Windows x64"};
static int page, hover = -1, focus = -1, W = 1160, H = 754, L = 225, R = 1128, M = 903;
static double scale = 1;
static HDC dc;
static HFONT fonts[50][2];
static const wchar_t *face = L"Segoe UI";
static bool high, light;
struct Palette {
  COLORREF bg, nav, panel, raised, line, ink, muted, accent, soft, good, warn, bad, button;
};
static Palette c;
static void colors() {
  HIGHCONTRASTW hc = {};
  hc.cbSize = sizeof(hc);
  high = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) &&
         (hc.dwFlags & HCF_HIGHCONTRASTON);
  DWORD systemLight = 0, len = sizeof(DWORD);
  RegGetValueW(HKEY_CURRENT_USER,
               L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
               L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &systemLight, &len);
  light = prefs.theme == 2 || (!prefs.theme && systemLight);
  c = light
          ? Palette{RGB(242, 246, 250), RGB(250, 252, 254), RGB(255, 255, 255), RGB(236, 242, 248),
                    RGB(212, 222, 232), RGB(20, 32, 49),    RGB(75, 93, 115),   RGB(0, 99, 155),
                    RGB(220, 239, 252), RGB(0, 115, 88),    RGB(151, 78, 0),    RGB(175, 42, 59),
                    RGB(255, 255, 255)}
          : Palette{RGB(15, 18, 23), RGB(19, 23, 29),    RGB(25, 30, 38),    RGB(34, 41, 51),
                    RGB(46, 54, 65), RGB(241, 245, 251), RGB(163, 178, 197), RGB(87, 212, 255),
                    RGB(22, 54, 72), RGB(98, 224, 179),  RGB(252, 191, 105), RGB(255, 122, 136),
                    RGB(5, 27, 40)};
  if (high) {
    auto bg = GetSysColor(COLOR_WINDOW), txt = GetSysColor(COLOR_WINDOWTEXT);
    c = {bg, bg, bg, bg, txt, txt, txt, GetSysColor(COLOR_HOTLIGHT), bg, txt, txt, txt, bg};
  }
}
static int px(double x) { return (int)round(x * scale); }
static void clearFonts() {
  for (auto &pair : fonts)
    for (auto &f : pair)
      if (f) {
        DeleteObject(f);
        f = NULL;
      }
}
static HFONT font(int size, bool bold) {
  HFONT &f = fonts[size][bold];
  if (!f)
    f = CreateFontW(-px(size), 0, 0, 0, bold ? 600 : 400, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                    face);
  return f;
}
static COLORREF mix(COLORREF a, COLORREF b, double f) {
  return RGB(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * f,
             GetGValue(a) + (GetGValue(b) - GetGValue(a)) * f,
             GetBValue(a) + (GetBValue(b) - GetBValue(a)) * f);
}
static void box(int x, int y, int w, int h, COLORREF bg, int radius = 0,
                COLORREF border = CLR_INVALID) {
  if (w < 1 || h < 1)
    return;
  SetDCBrushColor(dc, bg);
  SetDCPenColor(dc, border == CLR_INVALID ? bg : border);
  if (radius)
    RoundRect(dc, px(x), px(y), px(x + w), px(y + h), px(radius * 2), px(radius * 2));
  else
    Rectangle(dc, px(x), px(y), px(x + w), px(y + h));
}
static void panel(int x, int y, int w, int h) { box(x, y, w, h, c.panel, 12, c.line); }
static void dot(int x, int y, int r, COLORREF color) {
  SetDCBrushColor(dc, color);
  SetDCPenColor(dc, color);
  Ellipse(dc, px(x - r), px(y - r), px(x + r), px(y + r));
}
static void line(int x, int y, int x2, int y2, COLORREF col) {
  SetDCPenColor(dc, col);
  MoveToEx(dc, px(x), px(y), NULL);
  LineTo(dc, px(x2), px(y2));
}
static void txt(int x, int y, int w, int h, const wchar_t *s, int size = 15,
                COLORREF color = CLR_INVALID, bool bold = false, int align = DT_LEFT) {
  if (w < 1)
    return;
  RECT r = {px(x), px(y), px(x + w), px(y + h)};
  SelectObject(dc, font(size, bold));
  SetTextColor(dc, color == CLR_INVALID ? c.ink : color);
  DrawTextW(dc, s && *s ? s : L"—", -1, &r,
            align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}
static const wchar_t *str(const wchar_t *format, ...) {
  static wchar_t values[32][384];
  static int cursor;
  wchar_t *out = values[cursor++ % 32];
  va_list args;
  va_start(args, format);
  _vsnwprintf_s(out, 384, _TRUNCATE, format, args);
  va_end(args);
  return out;
}
static const wchar_t *val(double v, const wchar_t *u = L"") {
  return v < 0 || !isfinite(v) ? L"—" : str(v >= 1000 ? L"%.0f%ls" : L"%.1f%ls", v, u);
}
static void label(int x, int y, int w, const wchar_t *s) { txt(x, y, w, 22, s, 13, c.muted, true); }
struct Hit {
  int id, x, y, w, h;
  wchar_t hint[300];
};
static Hit hits[128];
static int nh;
static DWORD hoveredAt;
static bool hintOn;
static Hit *find(int id) {
  for (int i = 0; i < nh; i++)
    if (hits[i].id == id)
      return hits + i;
  return NULL;
}
static int hitAt(int x, int y) {
  for (int i = nh - 1; i >= 0; i--) {
    auto &a = hits[i];
    if (x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h)
      return a.id;
  }
  return -1;
}
static void target(int id, int x, int y, int w, int h, const wchar_t *hint) {
  if (id < 0 || nh >= 128)
    return;
  Hit &a = hits[nh++];
  a = {id, x, y, w, h, {}};
  copyText(a.hint, hint ? hint : L"");
  if (focus == id) {
    RECT r = {px(x - 2), px(y - 2), px(x + w + 2), px(y + h + 2)};
    FrameRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, c.accent);
    FrameRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
  }
}
static void button(int id, int x, int y, int w, const wchar_t *text, int kind = 0,
                   const wchar_t *hint = nullptr, int h = 36) {
  bool primary = kind == 1 || kind == 3, on = id >= 0 && hover == id;
  COLORREF bg = kind == 3 ? c.bad : primary ? c.accent : kind == 2 ? c.soft : c.raised;
  if (on)
    bg = mix(bg, primary ? c.panel : c.accent, .13);
  box(x, y, w, h, bg, 7, primary ? bg : on || kind == 2 ? c.accent : c.line);
  txt(x + 6, y, w - 12, h, text, 14,
      id < 0      ? c.muted
      : primary   ? c.button
      : kind == 2 ? c.accent
                  : c.ink,
      true, DT_CENTER);
  target(id, x, y, w, h, hint ? hint : text);
}
static void icon(int x, int y, int k, COLORREF color) {
  HPEN pen = CreatePen(PS_SOLID, px(1.6), color);
  auto old = SelectObject(dc, pen);
  auto b = SelectObject(dc, GetStockObject(NULL_BRUSH));
  auto path = [&](const int *p, int n) {
    MoveToEx(dc, px(x + p[0]), px(y + p[1]), NULL);
    for (int i = 2; i < n; i += 2)
      LineTo(dc, px(x + p[i]), px(y + p[i + 1]));
  };
#define PATH(...)                                                                                  \
  {                                                                                                \
    const int pts[] = {__VA_ARGS__};                                                               \
    path(pts, sizeof(pts) / sizeof(int));                                                          \
  }
  auto circle = [&](int cx, int cy, int r) {
    Ellipse(dc, px(x + cx - r), px(y + cy - r), px(x + cx + r), px(y + cy + r));
  };
  auto rect = [&](int a, int b, int w, int h) {
    RoundRect(dc, px(x + a), px(y + b), px(x + a + w), px(y + b + h), px(3), px(3));
  };
  switch (k) {
  case Home:
    for (int i = 0; i < 4; i++)
      rect(1 + i % 2 * 11, 1 + i / 2 * 11, 8, 8);
    break;
  case Suite:
    Arc(dc, px(x + 1), px(y + 2), px(x + 21), px(y + 22), px(x + 21), px(y + 19), px(x),
        px(y + 19));
    PATH(11, 12, 16, 7);
    circle(11, 12, 2);
    break;
  case Orbit:
    PATH(11, 1, 20, 6, 20, 16, 11, 21, 2, 16, 2, 6, 11, 1);
    PATH(2, 6, 11, 11, 20, 6);
    PATH(11, 11, 11, 21);
    break;
  case Stress:
    PATH(12, 1, 3, 13, 10, 13, 9, 21, 19, 8, 12, 8, 12, 1);
    break;
  case Monitor:
    PATH(0, 12, 5, 12, 9, 3, 13, 19, 17, 10, 22, 10);
    break;
  case Results:
    PATH(2, 3, 2, 20, 21, 20);
    PATH(7, 16, 7, 11);
    PATH(12, 16, 12, 5);
    PATH(17, 16, 17, 8);
    break;
  case History:
    circle(11, 11, 9);
    PATH(11, 5, 11, 11, 16, 14);
    break;
  case Compare:
    PATH(1, 6, 20, 6, 15, 1);
    PATH(20, 16, 1, 16, 6, 21);
    break;
  case Options:
    circle(11, 11, 4);
    circle(11, 11, 8);
    for (int i = 0; i < 8; i++) {
      double a = i * .785398;
      PATH((int)round(11 + 8 * cos(a)), (int)round(11 + 8 * sin(a)), (int)round(11 + 11 * cos(a)),
           (int)round(11 + 11 * sin(a)));
    }
    break;
  case About:
    circle(11, 11, 9);
    PATH(11, 10, 11, 16);
    PATH(11, 6, 11, 8);
    break;
  case 10:
    rect(3, 3, 16, 16);
    rect(7, 7, 8, 8);
    for (int i = 7; i <= 15; i += 4) {
      PATH(i, 0, i, 3);
      PATH(i, 19, i, 22);
      PATH(0, i, 3, i);
      PATH(19, i, 22, i);
    }
    break;
  case 11:
    rect(1, 3, 20, 14);
    PATH(7, 21, 15, 21);
    PATH(11, 17, 11, 21);
    break;
  case 12:
    rect(0, 5, 22, 12);
    for (int i = 5; i < 21; i += 4) {
      PATH(i, 9, i, 13);
      PATH(i, 17, i, 20);
    }
    break;
  case 13:
    PATH(1, 13, 5, 3, 17, 3, 21, 13);
    rect(1, 12, 20, 7);
    PATH(14, 15, 18, 15);
    break;
  }
#undef PATH
  SelectObject(dc, b);
  SelectObject(dc, old);
  DeleteObject(pen);
}
static void progress(int x, int y, int w, double part, COLORREF col) {
  box(x, y, w, 5, c.line, 2);
  box(x, y, (int)(w * fmin(1, fmax(0, part))), 5, col, 2);
}
static int navigationY(int k) {
  return k >= 8 ? H - 111 + (k - 8) * 44 : k < 5 ? 113 + k * 46 : 396 + (k - 5) * 46;
}
static void nav() {
  box(0, 0, 194, H, c.nav);
  line(193, 0, 193, H, c.line);
  DrawIconEx(dc, px(17), px(20), LoadIconW(GetModuleHandle(NULL), MAKEINTRESOURCEW(1)), px(43),
             px(43), 0, NULL, DI_NORMAL);
  txt(67, 17, 90, 45, L"Pulse", 27, c.ink, true);
  txt(150, 25, 37, 32, L"4.0", 14, c.accent, true);
  label(24, 82, 150, L"WORKSPACE");
  label(24, 365, 150, L"ANALYSIS");
  line(18, H - 126, 176, H - 126, c.line);
  for (int k = 0; k <= 9; ++k) {
    int y = navigationY(k);
    if (page == k || hover == k)
      box(12, y, 169, 41, page == k ? c.soft : c.raised, 8);
    COLORREF col = k == page ? c.accent : hover == k ? c.ink : c.muted;
    icon(25, y + 10, k, col);
    txt(60, y, 120, 41, titles[k], 15, col, page == k);
    target(k, 12, y, 169, 41, intros[k]);
  }
  txt(L, 24, M - 240, 42, titles[page], 30, c.ink, true);
  txt(L, 67, M - 240, 24, intros[page], 15, c.muted);
  if (busy)
    button(Start, R - 164, 36, 164, stopped() ? L"Stopping…" : L"Stop   ·   Esc", 3);
  else if (page == Orbit)
    button(StartOrbit, R - 168, 36, 168, L"Run Orbit", 1);
  else if (page == Stress)
    button(StartStress, R - 168, 36, 168, armed ? L"Confirm stress" : L"Review & start",
           armed ? 3 : 1);
  else
    button(Start, R - 186, 36, 186, L"Start benchmark", 1, L"Run the selected suite   •   F5", 42);
}
} // namespace ui
