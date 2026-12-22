#pragma once
#include <wincodec.h>
#include "../core/Statistics.h"
#include "Text.h"

namespace PulseReport {
inline const wchar_t *profileTitle(const Entry &e) {
  static const wchar_t *names[] = {L"Quick", L"Standard", L"Extended", L"Custom", L"Legacy"};
  return e.method == 3 ? (e.passes == 1 ? L"Legacy Quick" : L"Legacy Extended")
                       : names[e.config.profile];
}
inline const wchar_t *missing(const Entry &e, int i) {
  return e.method == 3 ? L"No record" : selected(e.config, i) ? L"Unavailable" : L"Skipped";
}
inline bool html(FILE *f, const Entry &e) {
  fputs(R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'">
<title>Pulse 4.0 · Benchmark report</title>
<style>
*{box-sizing:border-box}body{font:16px/1.5 "Segoe UI",system-ui,sans-serif;background:#101419;color:#edf3f7;padding:4%;max-width:1120px;margin:auto;overflow-wrap:anywhere}
header{display:flex;align-items:center;flex-wrap:wrap;gap:20px;justify-content:space-between;border-bottom:1px solid #364047;padding-bottom:18px}
b,th,h2{color:#68dcff}h2{font-size:16px;letter-spacing:.02em}header b{font-size:22px}
h1{font-size:32px;font-weight:600;line-height:1.25;margin-bottom:6px}
p,small{color:#c2ceda}article{background:#19212a;padding:12px 24px;margin:16px 0;border-radius:16px}
section{overflow:auto}table{width:100%;border-collapse:collapse;text-align:right;font-variant-numeric:tabular-nums;white-space:nowrap}
th,td{padding:10px;border-bottom:1px solid #364047}tr:last-child td{border:0}th:first-child,td:first-child{text-align:left}
aside{white-space:pre-wrap;padding:10px 0}mark{color:#ffd987;background:none}
@media print{body,article{background:white;padding:0}body,b,th,h2,p,small,mark{color:black}article{break-inside:avoid}table{white-space:normal;font-size:12px}}
</style><header><b>∿ &nbsp; Pulse 4.0</b><span>)HTML",
        f);
  auto text = [&](const wchar_t *s) { writeString(f, s, Encoding::HTML); };
  text(e.date);
  fputs("</span></header><h1>", f);
  text(e.name[0] ? e.name : L"Benchmark results");
  fputs("</h1><b>", f);
  text(profileTitle(e));
  fprintf(f, " &nbsp; · &nbsp; Method %d &nbsp; · &nbsp; %d pass%s", e.method, e.passes,
          e.passes == 1 ? "" : "es");
  if (e.elapsed)
    fprintf(f, " &nbsp; · &nbsp; %.2f s elapsed", e.elapsed);
  fputs("</b><p>", f);
  text(e.processor);
  fputs("<br>", f);
  text(e.gpu);
  if (e.ram[0]) {
    fputs("<br>", f);
    text(e.ram);
  }
  if (e.os[0]) {
    fputs("<br>", f);
    text(e.os);
  }
  if (e.drive) {
    wchar_t volume[] = {e.drive, 0};
    fputs("<br>Drive ", f);
    text(volume);
  }
  fputs("</p><aside>", f);
  text(e.notes);
  fputs("</aside>", f);
  if (e.method == 3)
    fputs("<p>Imported summary. Raw samples and worker counts are unavailable.</p>", f);
  else
    fprintf(f,
            "<p>CPU workers %d · %.3g s target · RAM %d MiB, %d worker(s) · Disk %d MiB, random QD "
            "%d</p>",
            e.config.threads, e.config.seconds, e.config.memoryMiB, e.config.memoryThreads,
            e.config.blocks * 4, e.config.queueDepth);
  if (e.background)
    fputs("<p><mark>Background activity was detected before this run.</mark></p>", f);
  for (int g = 0; g < 4; g++) {
    fputs("<article><h2>", f);
    text(groups[g]);
    fputs("</h2><section><table><tr><th>Test</th><th>Median</th><th>Unit</th><th>Mean</th><th>SD</"
          "th><th>CV</"
          "th><th>Outliers</th><th>Passes</th></tr>",
          f);
    for (int i = beginAt[g]; i < beginAt[g + 1]; i++) {
      auto d = stats::describe(e.sample[i], e.count[i]);
      fputs("<tr><td>", f);
      text(jobs[i]);
      fputs("</td><td>", f);
      if (e.score[i])
        fprintf(f, "<b>%.6g</b>", e.score[i]);
      else
        text(missing(e, i));
      fputs("</td><td>", f);
      text(units[i]);
      fputs("</td><td>", f);
      if (d.count)
        fprintf(f, "%.6g", d.mean);
      fputs("</td><td>", f);
      if (d.count >= 2)
        fprintf(f, "%.5g", d.sd);
      fputs("</td><td>", f);
      if (d.count >= 2)
        fprintf(f, "%s%.2f%%%s", d.unstable() ? "<mark>" : "", d.cv,
                d.unstable() ? " !</mark>" : "");
      fputs("</td><td>", f);
      if (d.count >= 5)
        fprintf(f, "%d", d.outliers);
      fputs("</td><td>", f);
      for (int j = 0; j < d.count; j++)
        fprintf(f, "%s%.6g", j ? " · " : "", e.sample[i][j]);
      fputs("</td></tr>", f);
    }
    fputs("</table></section>", f);
    if (g == 0 && e.score[0] && e.score[1])
      fprintf(f, "<p>Multi-thread scaling · %.4g × single thread</p>", e.score[1] / e.score[0]);
    if (g == 0 && e.matrixGflops)
      fprintf(f, "<p>Matrix · %.4g GFLOPS</p>", e.matrixGflops);
    if (g == 1 && e.gpuMilliseconds)
      fprintf(f, "<p>GPU dispatch · %.4g ms</p>", e.gpuMilliseconds);
    if (g == 1 && e.gpuCopyGBs)
      fprintf(f, "<p>GPU copy · %.4g GB/s</p>", e.gpuCopyGBs);
    if (g == 2 && e.cacheNs[0] && e.cacheNs[1] && e.cacheNs[2])
      fprintf(f, "<p>Access latency · 16 KiB %.4g ns · 256 KiB %.4g ns · 4 MiB %.4g ns</p>",
              e.cacheNs[0], e.cacheNs[1], e.cacheNs[2]);
    if (g == 3)
      for (int j = 0; j < 4; j++)
        if (e.storageUs[j]) {
          fputs("<p>", f);
          text(jobs[8 + j]);
          fprintf(f, " · %.4g µs mean completion</p>", e.storageUs[j]);
        }
    fputs("</article>", f);
  }
  return fputs("<small>Higher is better for throughput. Lower is better for latency. CV is sample "
               "standard deviation divided by the mean. A ! marks a CV over 5% or an outlier in "
               "runs of at least three passes. Compare only matching methods and "
               "workloads.</small></html>",
               f) >= 0 &&
         !ferror(f);
}

// WIC encodes directly from a top-down GDI DIB. Stream into memory first to keep
// all file replacement, failure and cleanup logic shared across report formats.
struct Encoder {
  HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  IWICImagingFactory *factory = nullptr;
  IWICBitmapEncoder *encoder = nullptr;
  IWICBitmapFrameEncode *frame = nullptr;
  IStream *stream = nullptr;
  ~Encoder() {
    if (frame)
      IWICBitmapFrameEncode_Release(frame);
    if (encoder)
      IWICBitmapEncoder_Release(encoder);
    if (factory)
      IWICImagingFactory_Release(factory);
    if (stream)
      IStream_Release(stream);
    if (SUCCEEDED(apartment))
      CoUninitialize();
  }
  bool save(FILE *f, int w, int h, BYTE *bits) {
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory, (void **)&factory)) ||
        FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) ||
        FAILED(IWICImagingFactory_CreateEncoder(factory, GUID_ContainerFormatPng, nullptr,
                                                &encoder)) ||
        FAILED(IWICBitmapEncoder_Initialize(encoder, stream, WICBitmapEncoderNoCache)) ||
        FAILED(IWICBitmapEncoder_CreateNewFrame(encoder, &frame, nullptr)) ||
        FAILED(IWICBitmapFrameEncode_Initialize(frame, nullptr)) ||
        FAILED(IWICBitmapFrameEncode_SetSize(frame, w, h)) ||
        FAILED(IWICBitmapFrameEncode_SetPixelFormat(frame, &format)) ||
        !IsEqualGUID(format, GUID_WICPixelFormat24bppBGR) ||
        FAILED(IWICBitmapFrameEncode_WritePixels(frame, h, w * 3, w * h * 3, bits)) ||
        FAILED(IWICBitmapFrameEncode_Commit(frame)) || FAILED(IWICBitmapEncoder_Commit(encoder)))
      return false;
    HGLOBAL mem;
    STATSTG status = {};
    if (FAILED(GetHGlobalFromStream(stream, &mem)) ||
        FAILED(IStream_Stat(stream, &status, STATFLAG_NONAME)) || !status.cbSize.QuadPart ||
        status.cbSize.QuadPart > GlobalSize(mem))
      return false;
    void *p = GlobalLock(mem);
    if (!p)
      return false;
    size_t bytes = status.cbSize.QuadPart;
    bool ok = fwrite(p, 1, bytes, f) == bytes;
    GlobalUnlock(mem);
    return ok;
  }
};
inline bool png(FILE *f, const Entry &e) {
  constexpr int w = 1440, h = 940;
  BITMAPINFO info = {};
  info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 24, BI_RGB};
  void *bits = nullptr;
  HDC dc = CreateCompatibleDC(nullptr);
  if (!dc)
    return false;
  HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
  HGDIOBJ old = bmp ? SelectObject(dc, bmp) : nullptr;
  bool ok = false;
  if (old && bits) {
    constexpr COLORREF ink = RGB(236, 245, 251), dim = RGB(165, 184, 201), blue = RGB(86, 216, 252),
                       bg = RGB(16, 20, 25), panel = RGB(26, 34, 43), line = RGB(49, 64, 79),
                       amber = RGB(255, 205, 130);
    bool valid = true;
    auto rect = [&](int x, int y, int dx, int dy, COLORREF c, int radius = 0) {
      HBRUSH b = CreateSolidBrush(c);
      if (!b) {
        valid = false;
        return;
      }
      auto prev = SelectObject(dc, b);
      auto pen = SelectObject(dc, GetStockObject(NULL_PEN));
      if (!RoundRect(dc, x, y, x + dx, y + dy, radius, radius))
        valid = false;
      SelectObject(dc, prev);
      SelectObject(dc, pen);
      DeleteObject(b);
    };
    auto text = [&](int x, int y, int width, int size, COLORREF color, const wchar_t *s,
                    bool right = false, bool bold = false) {
      if (!*s)
        return;
      HFONT font = CreateFontW(-size, 0, 0, 0, bold ? 600 : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                               ANTIALIASED_QUALITY, 0, L"Segoe UI");
      if (!font) {
        valid = false;
        return;
      }
      auto prev = SelectObject(dc, font);
      SetTextColor(dc, color);
      SetBkMode(dc, TRANSPARENT);
      RECT r = {x, y, x + width, y + size * 2};
      if (!DrawTextW(dc, s, -1, &r,
                     DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX |
                         (right ? DT_RIGHT : 0)))
        valid = false;
      SelectObject(dc, prev);
      DeleteObject(font);
    };
    rect(0, 0, w, h, bg);
    HPEN wave = CreatePen(PS_SOLID, 6, blue);
    if (wave) {
      auto prev = SelectObject(dc, wave);
      POINT points[] = {{60, 69}, {82, 69}, {95, 42}, {112, 91}, {124, 62}, {134, 69}, {151, 69}};
      Polyline(dc, points, 7);
      SelectObject(dc, prev);
      DeleteObject(wave);
    }
    text(169, 31, 420, 34, ink, L"Pulse 4.0", false, true);
    text(750, 47, 630, 22, dim, e.date, true);
    rect(60, 112, 1320, 2, line);
    text(60, 124, 940, 44, ink, e.name[0] ? e.name : L"Benchmark results", false, true);
    text(1010, 143, 370, 28, blue, profileTitle(e), true, true);
    text(60, 207, 1320, 22, dim, e.processor);
    text(60, 245, 1320, 22, dim, e.gpu);
    wchar_t buf[200];
    for (int g = 0; g < 4; g++) {
      int x = 60 + (g % 2) * 674, y = 316 + (g / 2) * 254;
      rect(x, y, 646, 232, panel, 28);
      text(x + 28, y + 14, 370, 25, blue, groups[g], false, true);
      text(x + 395, y + 24, 222, 17, dim, L"MEDIAN", true, true);
      rect(x + 28, y + 72, 590, 2, line);
      for (int i = beginAt[g]; i < beginAt[g + 1]; ++i) {
        int row = y + 81 + (i - beginAt[g]) * 34;
        text(x + 28, row, 280, 20, ink, jobs[i]);
        if (e.score[i])
          swprintf(buf, 200, L"%.6g  %ls", e.score[i], units[i]);
        else
          assign(buf, missing(e, i));
        bool unstable = stats::describe(e.sample[i], e.count[i]).unstable();
        text(x + 313, row, 304, 20, unstable ? amber : e.score[i] ? ink : dim, buf, true, true);
      }
      if (g == 1 && e.gpuCopyGBs) {
        text(x + 28, y + 115, 280, 20, dim, L"GPU copy (unscored)");
        swprintf(buf, 200, L"%.5g  GB/s", e.gpuCopyGBs);
        text(x + 313, y + 115, 304, 20, dim, buf, true);
      }
      if (g == 1 && e.gpuMilliseconds) {
        text(x + 28, y + 149, 280, 20, dim, L"GPU dispatch");
        swprintf(buf, 200, L"%.5g  ms", e.gpuMilliseconds);
        text(x + 313, y + 149, 304, 20, dim, buf, true);
      }
    }
    swprintf(
        buf, 200,
        L"Method %d    /    %d pass%ls    /    %.3g s target    /    %d MiB file    /    QD %d",
        e.method, e.passes, e.passes == 1 ? L"" : L"es", e.config.seconds, e.config.blocks * 4,
        e.config.queueDepth);
    text(60, 839, 860, 21, ink, buf);
    text(60, 876, 880, 18, dim,
         L"Lower latency is better. Amber values indicate variable samples.");
    if (e.background)
      text(920, 843, 460, 20, amber, L"Background load detected", true);
    else if (e.method == 3)
      text(920, 843, 460, 20, dim, L"Imported summary", true);
    else {
      swprintf(buf, 200, L"%d CPU workers    /    %d MiB RAM setting", e.config.threads,
               e.config.memoryMiB);
      text(920, 843, 460, 20, dim, buf, true);
    }
    GdiFlush();
    Encoder encoder;
    ok = valid && encoder.save(f, w, h, (BYTE *)bits);
    SelectObject(dc, old);
  }
  if (bmp)
    DeleteObject(bmp);
  DeleteDC(dc);
  return ok;
}
} // namespace PulseReport
