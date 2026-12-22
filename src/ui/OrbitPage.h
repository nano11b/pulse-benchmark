#pragma once
#include <wincodec.h>
#include <fcntl.h>
#include <io.h>

namespace ui {
// Decode the embedded frame once. It comes from the same Eclipse renderer,
// captured offline. No DirectX initialization or device probing during paint.
struct OrbitPreview {
  static constexpr UINT w = 960, h = 540;
  BYTE *pixels = nullptr;
  bool tried = false;
  ~OrbitPreview() { free(pixels); }
  bool load() {
    if (tried)
      return pixels != nullptr;
    if (busy)
      return false;
    tried = true;
    HRSRC item = FindResourceW(nullptr, MAKEINTRESOURCEW(204), RT_RCDATA);
    if (!item)
      return false;
    auto data = (BYTE *)LockResource(LoadResource(nullptr, item));
    IWICImagingFactory *factory = nullptr;
    IWICStream *stream = nullptr;
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICFormatConverter *format = nullptr;
    UINT iw = 0, ih = 0;
    constexpr UINT size = w * h * 3;
    bool ready =
        data &&
        SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IWICImagingFactory, (void **)&factory)) &&
        SUCCEEDED(IWICImagingFactory_CreateStream(factory, &stream)) &&
        SUCCEEDED(IWICStream_InitializeFromMemory(stream, data, SizeofResource(nullptr, item))) &&
        SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(
            factory, (IStream *)stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(decoder, 0, &frame)) &&
        SUCCEEDED(IWICBitmapFrameDecode_GetSize(frame, &iw, &ih)) && iw == w && ih == h &&
        SUCCEEDED(IWICImagingFactory_CreateFormatConverter(factory, &format)) &&
        SUCCEEDED(IWICFormatConverter_Initialize(
            format, (IWICBitmapSource *)frame, GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone,
            nullptr, 0, WICBitmapPaletteTypeCustom)) &&
        (pixels = (BYTE *)malloc(size)) &&
        SUCCEEDED(IWICFormatConverter_CopyPixels(format, nullptr, w * 3, size, pixels));
    DROP(format);
    DROP(frame);
    DROP(decoder);
    DROP(stream);
    DROP(factory);
    if (!ready) {
      free(pixels);
      pixels = nullptr;
    }
    return ready;
  }
  void draw(int x, int y, int width, int height) {
    if (!load()) {
      box(x, y, width, height, c.raised, 9);
      icon(x + width / 2 - 11, y + height / 2 - 11, Orbit, c.accent);
      return;
    }
    BITMAPINFO bmi{};
    auto &b = bmi.bmiHeader;
    b.biSize = sizeof(b);
    b.biWidth = w;
    b.biHeight = -(LONG)h;
    b.biPlanes = 1;
    b.biBitCount = 24;
    int saved = SaveDC(dc);
    if (!saved)
      return;
    HRGN clip =
        CreateRoundRectRgn(px(x), px(y), px(x + width) + 1, px(y + height) + 1, px(16), px(16));
    if (clip) {
      ExtSelectClipRgn(dc, clip, RGN_AND);
      DeleteObject(clip);
    }
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, px(x), px(y), px(x + width) - px(x), px(y + height) - px(y), 0, 0, w, h,
                  pixels, &bmi, DIB_RGB_COLORS, SRCCOPY);
    RestoreDC(dc, saved);
  }
};

static const wchar_t *orbitQuality(int q) {
  return q == 1 ? L"Performance" : q == 2 ? L"Ultra" : L"Balanced";
}
static void orbitSetup() {
  panel(L, 110, M, 98);
  int x = L + 20, w = M - 580;
  label(x, 126, w, L"Graphics adapter");
  button(busy ? -1 : Gpu, x, 154, w, *sys.gpu ? sys.gpu : L"No adapter available", 0, sys.gpu);
  x += w + 16;
  label(x, 126, 220, L"Render resolution");
  button(busy ? -1 : Resolution, x, 154, 132,
         str(L"%d × %d", widths[resolution], heights[resolution]), 0,
         L"Choose 720p, 1080p, 1440p or 4K");
  button(busy ? -1 : CustomSize, x + 138, 154, 80, L"Custom", resolution == 4 ? 2 : 0,
         L"Enter a custom width and height");
  x += 234;
  label(x, 126, 132, L"Quality");
  button(busy ? -1 : Quality, x, 154, 132, orbitQuality(quality), 0,
         L"Changes ray steps, reflections, shadows, particles and sample count");
  x += 148;
  label(x, 126, 142, L"Display mode");
  button(busy ? -1 : Full, x, 154, R - x - 20, fullscreen ? L"Fullscreen" : L"Windowed", 0,
         L"Toggle borderless fullscreen on this monitor");
}
static OrbitPreview orbitPreview;
static void orbitIntro() {

  int w = (int)fmin(M * 56 / 100, (H - 430) * 16 / 9), h = w * 9 / 16;
  panel(L, 224, M, h + 40);
  orbitPreview.draw(L + 20, 244, w, h);
  int x = L + w + 46, r = R - x - 20;
  label(x, 246, r, L"SCENE PREVIEW");
  txt(x, 272, r, 42, L"Eclipse", 30, c.ink, true);
  txt(x, 317, r, 25, L"An orbital sculpture above mirrored glass.", 15, c.muted);
  txt(x, 340, r, 25, L"A fixed camera path and animated lighting.", 15, c.muted);
  int y = 244 + h - 119;
  line(x, y, R - 20, y, c.line);
  auto row = [&](int index, const wchar_t *name, const wchar_t *value) {
    txt(x, y + 10 + index * 35, r / 2, 32, name, 15, c.muted);
    txt(x + r / 2, y + 10 + index * 35, r - r / 2, 32, value, 15, c.ink, true, DT_RIGHT);
  };
  row(0, L"Reflections", quality == 1 ? L"Sky only" : L"Ray marched");
  row(1, L"Particles", quality == 1 ? L"256" : quality == 2 ? L"4,096" : L"1,024");
  row(2, L"Samples per pixel", quality == 2 ? L"2" : L"1");
  y = 280 + h;
  panel(L, y, M, H - 25 - y);
  bool failure = !rendering && scene.status[0];
  const wchar_t *title = rendering ? L"Rendering in a separate window"
                         : failure ? L"Capture interrupted"
                                   : L"How the test runs";
  txt(L + 22, y + 12, M - 44, 32, title, 18, failure ? c.warn : c.ink, true);
  txt(L + 22, y + 49, M - 44, 24,
      failure ? scene.status
              : L"After a 1-second warm-up, Pulse measures 15 seconds of frame times, including "
                L"presentation and GPU synchronization.",
      14, c.muted);
  txt(L + 22, y + 74, M - 44, 24,
      L"Keep the scene visible. Press Esc to stop. Compare results only at the same resolution, "
      L"quality and display mode.",
      14, c.muted);
}
static const wchar_t *orbitNumber(double n, const wchar_t *unit = L"") {
  return n > 0 ? str(L"%.2f%ls", n, unit) : L"—";
}
static void orbitPlot(int x, int y, int w, int h) {
  panel(x, y, w, h);
  txt(x + 20, y + 14, w - 162, 32, L"Frame time", 18, c.ink, true);
  txt(x + w - 149, y + 14, 130, 32, str(L"%d frames", scene.frames), 14, c.muted, false, DT_RIGHT);
  int left = x + 62, top = y + 66, bottom = y + h - 71, cols = w - 84;
  double maximum = ceil(scene.peak), cutoff = fmax(1000. / 30., 2 * scene.p50);
  for (int i = 0; i <= 4; ++i) {
    int pos = bottom - (bottom - top) * i / 4;
    line(left, pos, left + cols, pos, c.line);
    txt(x + 7, pos - 10, 47, 20, str(L"%.1f", maximum * i / 4.), 12, c.muted, false, DT_RIGHT);
  }
  // Uniform frame-index buckets, retaining peaks rather than hiding long frames.
  int buckets = (int)fmin(cols, scene.frames), lastX = 0, lastY = 0;
  for (int i = 0; i < buckets; i++) {
    double peak = 0;
    for (int j = i * scene.frames / buckets; j < (i + 1) * scene.frames / buckets; ++j)
      peak = fmax(peak, scene.ms[j]);
    int bx = left + (int)((double)i * cols / fmax(1, buckets - 1)),
        by = bottom - (int)round(peak * (bottom - top) / maximum);
    line(bx, bottom, bx, by, mix(c.panel, c.accent, .18));
    if (i)
      line(lastX, lastY, bx, by, c.accent);
    if (peak > cutoff || buckets == 1)
      dot(bx, by, 2, c.warn);
    lastX = bx;
    lastY = by;
  }
  txt(left, bottom + 5, 100, 22, L"Frame 1", 12, c.muted);
  txt(left + cols - 110, bottom + 5, 110, 22, str(L"Frame %d", scene.frames), 12, c.muted, false,
      DT_RIGHT);
  txt(x + 20, bottom + 31, w - 40, 26,
      buckets < scene.frames ? L"Peak ms per column    •    Orange marks stutters"
                             : L"Milliseconds per frame    •    Orange marks stutters",
      13, c.muted);
}
static void orbitResults() {
  panel(L, 224, M, 168);
  txt(L + 20, 236, M - 190, 28,
      str(L"%ls    /    %d × %d    /    %ls    /    %ls", scene.adapter, scene.width, scene.height,
          orbitQuality(scene.quality), scene.fullscreen ? L"Fullscreen" : L"Windowed"),
      15, c.ink, true);
  button(busy ? -1 : SceneCSV, R - 146, 235, 126, L"Export CSV", 0,
         L"Save frame times and capture settings to a new CSV file", 32);
  int col = (M - 40) / 5;
  auto stat = [&](int i, const wchar_t *caption, const wchar_t *value) {
    int x = L + 20 + col * i;
    label(x, 277, col - 8, caption);
    txt(x, 300, col - 8, 36, value, 24, i ? c.ink : c.accent, true);
  };
  stat(0, L"Average FPS", orbitNumber(scene.fps));
  stat(1, L"1% low FPS", orbitNumber(scene.low));
  stat(2, L"0.1% low FPS", orbitNumber(scene.low01));
  stat(3, L"Stutters", str(L"%d", scene.stutters));
  stat(4, L"Capture", orbitNumber(scene.elapsed, L" s"));
  txt(L + 20, 346, M - 40, 27,
      L"Lows require 100 or 1,000 frames. Stutters exceed both 33.33 ms and twice the median frame "
      L"time.",
      14, c.muted);
  int y = 408, h = H - y - 25, w = M * 61 / 100;
  orbitPlot(L, y, w, h);
  int x = L + w + 16, details = R - x;
  panel(x, y, details, h);
  txt(x + 20, y + 14, details - 40, 32, L"Capture details", 18, c.ink, true);
  auto reading = [&](int i, const wchar_t *caption, double v, const wchar_t *unit = L" ms") {
    int by = y + 51 + i * (h - 65) / 9;
    txt(x + 20, by, details - 152, 24, caption, 14, c.muted);
    txt(R - 134, by, 114, 24, orbitNumber(v, unit), 14, c.ink, true, DT_RIGHT);
  };
  reading(0, L"Frame mean", scene.mean);
  reading(1, L"Median  /  P50", scene.p50);
  reading(2, L"P95", scene.p95);
  reading(3, L"P99", scene.slow);
  reading(4, L"P99.9", scene.p999);
  reading(5, L"Longest frame", scene.peak);
  reading(6, L"CPU submission  /  mean", scene.cpuMs);
  reading(7, L"GPU time  /  mean", scene.gpuMs);
  reading(8, L"Local GPU memory", scene.vramMiB, L" MiB");
}
static void orbitPage() {
  orbitSetup();
  if (hasScene && !rendering)
    orbitResults();
  else
    orbitIntro();
}
static bool exportScene(const wchar_t *path) {
  if (rendering || !hasScene || scene.frames <= 0 || !path || !*path)
    return false;
  HANDLE file = CreateFileW(path, GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return false;
  int fd = _open_osfhandle((intptr_t)file, _O_BINARY | _O_WRONLY);
  FILE *out = fd >= 0 ? _fdopen(fd, "wb") : nullptr;
  bool ok = false;
  if (out) {
    ok = fputs("scene,width,height,quality,fullscreen,frame,frame_ms,elapsed_ms\r\n", out) >= 0;
    double elapsed = 0;
    for (int i = 0; ok && i < scene.frames; i++) {
      elapsed += scene.ms[i];
      ok = fprintf(out, "Eclipse-1,%d,%d,%ls,%d,%d,%.9f,%.9f\r\n", scene.width, scene.height,
                   orbitQuality(scene.quality), scene.fullscreen ? 1 : 0, i + 1, scene.ms[i],
                   elapsed) > 0;
    }
    ok = ok && !fflush(out) && !ferror(out) && FlushFileBuffers(file);
  }
  if (!ok) {
    FILE_DISPOSITION_INFO remove{TRUE};
    SetFileInformationByHandle(file, FileDispositionInfo, &remove, sizeof(remove));
  }
  if (out)
    return !fclose(out) && ok;
  if (fd >= 0)
    _close(fd);
  else
    CloseHandle(file);
  return false;
}
} // namespace ui
