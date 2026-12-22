#pragma once
#include <stdint.h>

namespace telemetry {
// RawSMBIOSData starts with four version bytes and the little-endian table length.
// Only Type 17 capacity presence and the configured transfer rate are inspected.
struct MemoryModules {
  unsigned count = 0, slow = 0, fast = 0;
  bool incomplete = false;
  bool read(const uint8_t *raw, unsigned bytes) {
    if (!raw || bytes < 8)
      return false;
    auto word = [](const uint8_t *p) { return unsigned(p[0]) | unsigned(p[1]) << 8; };
    auto dword = [word](const uint8_t *p) { return word(p) | word(p + 2) << 16; };
    unsigned length = dword(raw + 4);
    if (length > bytes - 8)
      return false;
    const uint8_t *p = raw + 8, *end = p + length;
    while (end - p >= 4) {
      unsigned size = p[1];
      if (size < 4 || end - p < size)
        return false;
      if (*p == 127)
        return count > 0;
      if (*p == 17) {
        if (size < 14 || word(p + 12) == 0xffff)
          return false;
        if (word(p + 12)) {
          ++count;
          unsigned speed = size >= 34 ? word(p + 32) : 0;
          if (speed == 0xffff)
            speed = size >= 92 ? dword(p + 88) : 0;
          if (!speed || speed > 100000)
            incomplete = true;
          else {
            if (!slow || speed < slow)
              slow = speed;
            if (speed > fast)
              fast = speed;
          }
        }
      }
      p += size;
      while (end - p >= 2 && (p[0] || p[1]))
        ++p;
      if (end - p < 2)
        return false;
      p += 2;
    }
    return p == end && count > 0;
  }
};
} // namespace telemetry
