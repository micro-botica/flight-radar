#pragma once

// Dutch postcodes as typed by a person. Pure logic, shared by the setup
// portal and the profile web page, and covered by the native tests.

#include <stddef.h>
#include <stdint.h>

#include <string>

namespace postcode {

// Spaces, control characters and characters without a shape. Phone keyboards,
// autofill and copy and paste can add them without the user seeing it. The
// setup page removes the same set in the browser: see kBlankClass in
// setup/portal_pages.h.
inline bool isBlank(uint32_t cp) {
  return cp <= 0x20 || (cp >= 0x7F && cp <= 0xA0) ||  // Controls, no-break space
         cp == 0xAD ||                                // Soft hyphen
         cp == 0x61C || cp == 0x1680 || cp == 0x180E ||
         (cp >= 0x2000 && cp <= 0x200F) ||  // Wide and zero width spaces, marks
         (cp >= 0x2028 && cp <= 0x202F) ||  // Separators, text direction
         (cp >= 0x205F && cp <= 0x206F) ||  // Word joiner, text direction
         cp == 0x3000 || cp == 0xFEFF;
}

// 4 digits (not starting with 0) and 2 letters, with any blanks in between.
// Returns the normalised form "1234 AB", or "" when invalid.
inline std::string normalize(const std::string& raw) {
  std::string s;
  for (size_t i = 0; i < raw.size();) {
    const uint8_t b = static_cast<uint8_t>(raw[i]);
    // Only UTF-8 sequences of up to 3 bytes: no blank needs more.
    const size_t len = b < 0x80 ? 1 : (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : 0;
    if (len == 0 || i + len > raw.size()) return "";
    uint32_t cp = len == 1 ? b : len == 2 ? b & 0x1F : b & 0x0F;
    for (size_t k = 1; k < len; k++) {
      const uint8_t next = static_cast<uint8_t>(raw[i + k]);
      if ((next & 0xC0) != 0x80) return "";
      cp = cp << 6 | (next & 0x3F);
    }
    i += len;
    if (isBlank(cp)) continue;
    if (cp >= 'a' && cp <= 'z') cp = cp - 'a' + 'A';
    const size_t n = s.size();
    const bool ok = n < 4 ? cp >= (n == 0 ? '1' : '0') && cp <= '9'
                          : n < 6 && cp >= 'A' && cp <= 'Z';
    if (!ok) return "";
    s += static_cast<char>(cp);
  }
  if (s.size() != 6) return "";
  return s.substr(0, 4) + " " + s.substr(4);
}

}  // namespace postcode
