#pragma once
#include <windows.h>
#include <math.h>
#include <stdio.h>

// Small, bounded text codecs for suite files. Decode once so every field, including
// unrecognized input, is checked for valid UTF-8 before it can reach the UI.
namespace PulseReport {
struct Input {
  wchar_t *text = nullptr;
  ~Input() { free(text); }
  bool read(const wchar_t *path) {
    FILE *f = _wfopen(path, L"rb");
    if (!f)
      return false;
    long n = fseek(f, 0, SEEK_END) ? 0 : ftell(f);
    bool valid = n > 0 && n <= 256 * 1024 && !fseek(f, 0, SEEK_SET);
    char *bytes = valid ? (char *)malloc(n + 1) : nullptr;
    valid = bytes && fread(bytes, 1, n, f) == (size_t)n && fgetc(f) == EOF && !ferror(f) &&
            !memchr(bytes, 0, n);
    fclose(f);
    if (valid) {
      bytes[n] = 0;
      text = (wchar_t *)malloc((n + 1) * sizeof(wchar_t));
      valid =
          text && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, -1, text, n + 1) > 0;
    }
    free(bytes);
    return valid;
  }
};

// Include the apostrophe itself in the reversible spreadsheet escape.
inline bool excel(const wchar_t *s) { return *s && wcschr(L"=+-@'\r\t\n ", *s); }

enum class Encoding { JSON, CSV, HTML };
inline bool writeString(FILE *out, const wchar_t *s, Encoding enc) {
  char utf8[8192];
  if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s, -1, utf8, sizeof(utf8), nullptr,
                           nullptr))
    return false;
  if (enc != Encoding::HTML)
    fputc('"', out);
  if (enc == Encoding::CSV && excel(s))
    fputc('\'', out);
  for (const unsigned char *p = (const unsigned char *)utf8; *p; p++) {
    if (enc == Encoding::JSON && *p < 32)
      fprintf(out, "\\u%04x", (unsigned)*p);
    else if (enc == Encoding::HTML && *p == '<')
      fputs("&lt;", out);
    else if (enc == Encoding::HTML && *p == '>')
      fputs("&gt;", out);
    else if (enc == Encoding::HTML && *p == '&')
      fputs("&amp;", out);
    else if (enc == Encoding::HTML && *p == '"')
      fputs("&quot;", out);
    else {
      if (enc == Encoding::JSON && (*p == '"' || *p == '\\'))
        fputc('\\', out);
      if (enc == Encoding::CSV && *p == '"')
        fputc('"', out);
      fputc(*p, out);
    }
  }
  if (enc != Encoding::HTML)
    fputc('"', out);
  return !ferror(out);
}

template <size_t NChars> bool assign(wchar_t (&dst)[NChars], const wchar_t *s) {
  size_t n = wcslen(s);
  if (n >= NChars)
    return false;
  memcpy(dst, s, (n + 1) * sizeof(wchar_t));
  return true;
}

// Parse a whole record, including CRLFs inside quoted notes, in place.
template <int Columns> bool csvRow(wchar_t *&p, wchar_t *(&cols)[Columns], bool legacy = false) {
  for (int i = 0; i < Columns; i++) {
    wchar_t *start = p, *w = p;
    if (*p == '"') {
      p++;
      for (;;) {
        if (!*p)
          return false;
        if (*p == '"') {
          p++;
          if (*p != '"')
            break;
        }
        *w++ = *p++;
      }
    } else {
      while (*p && *p != ',' && *p != '\r' && *p != '\n') {
        if (*p == '"')
          return false;
        *w++ = *p++;
      }
    }
    if (i + 1 < Columns) {
      if (*p != ',')
        return false;
      p++;
    } else {
      if (*p == '\r')
        p++;
      if (*p == '\n')
        p++;
      else if (*p)
        return false;
    }
    *w = 0;
    cols[i] = start + (!legacy && *start == '\'' && excel(start + 1));
  }
  return true;
}

inline bool digit(wchar_t c) { return c >= '0' && c <= '9'; }
// Enforce JSON number syntax in both formats. Reject hexadecimal, infinities,
// NaNs, overlong numbers, underflow and trailing garbage.
inline bool number(const wchar_t *&s, double &v) {
  const wchar_t *p = s;
  if (*p == '-')
    p++;
  if (!digit(*p))
    return false;
  if (*p == '0')
    p++;
  else
    while (digit(*p))
      p++;
  if (*p == '.') {
    p++;
    if (!digit(*p))
      return false;
    while (digit(*p))
      p++;
  }
  if (*p == 'e' || *p == 'E') {
    p++;
    if (*p == '+' || *p == '-')
      p++;
    if (!digit(*p))
      return false;
    while (digit(*p))
      p++;
  }
  if (p - s > 48)
    return false;
  wchar_t *end = nullptr;
  errno = 0;
  v = wcstod(s, &end);
  if (end != p || !isfinite(v) || errno == ERANGE)
    return false;
  s = p;
  return true;
}
inline bool decimal(const wchar_t *s, double &v) { return number(s, v) && !*s; }

struct JSONReader {
  wchar_t *p;
  void ws() {
    while (*p && wcschr(L" \r\n\t", *p))
      p++;
  }
  bool take(wchar_t c) {
    ws();
    if (*p != c)
      return false;
    p++;
    return true;
  }
  bool real(double &v) {
    ws();
    const wchar_t *s = p;
    if (!number(s, v))
      return false;
    p += (s - p);
    return true;
  }
  wchar_t *string() {
    if (!take('"'))
      return nullptr;
    wchar_t *s = p, *w = s;
    while (*p != '"') {
      if (*p < 32)
        return nullptr;
      wchar_t c = *p++;
      if (c == '\\') {
        if (!*p)
          return nullptr;
        c = *p++;
        const wchar_t *esc = L"\"\\/bfnrt";
        if (c == 'u') {
          c = 0;
          for (int j = 0; j < 4; j++) {
            wchar_t h = *p++;
            int hex = digit(h)               ? h - '0'
                      : h >= 'A' && h <= 'F' ? h - 'A' + 10
                      : h >= 'a' && h <= 'f' ? h - 'a' + 10
                                             : -1;
            if (hex < 0)
              return nullptr;
            c = c * 16 + hex;
          }
          if (!c)
            return nullptr;
        } else if (auto q = wcschr(esc, c))
          c = L"\"\\/\b\f\n\r\t"[q - esc];
        else
          return nullptr;
      }
      *w++ = c;
    }
    p++;
    *w = 0;
    // UTF-16 surrogate pairs may be introduced by JSON escapes.
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s, -1, nullptr, 0, nullptr, nullptr)
               ? s
               : nullptr;
  }
  // No recursion through untrusted fields. The caller defines the exact object
  // shape. Duplicate, missing and unknown keys fail regardless of key order.
  template <int Count, typename Parse>
  bool object(const wchar_t *const (&keys)[Count], Parse parse) {
    if (!take('{'))
      return false;
    bool seen[Count] = {};
    for (int i = 0; i < Count; i++) {
      if (i && !take(','))
        return false;
      auto key = string();
      if (!key || !take(':'))
        return false;
      int j = 0;
      while (j < Count && wcscmp(keys[j], key))
        ++j;
      if (j == Count || seen[j] || !parse(j))
        return false;
      seen[j] = true;
    }
    return take('}');
  }
};
} // namespace PulseReport
