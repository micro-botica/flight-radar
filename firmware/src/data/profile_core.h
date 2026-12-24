#pragma once

// Pure decision logic for ProfileStore, without Arduino or NVS so it can be
// tested on a PC.

#include <stddef.h>

#include <string>
#include <vector>

namespace profilecore {

// What to do when the active profile is set to newIndex.
struct ActiveChange {
  bool save = false;    // write to flash: the stored index differs
  bool notify = false;  // tell the listeners: the active profile differs
};

// storedActive is the index that is in flash now, currentActive the one in
// use. They can differ after loading, for example when the stored index was
// out of range. Writing flash pauses PSRAM and cache access (it can disturb
// the display), so only save when the stored index really changes.
inline ActiveChange activeChange(int storedActive, int currentActive, int newIndex) {
  ActiveChange c;
  c.save = newIndex != storedActive;
  c.notify = newIndex != currentActive;
  return c;
}

// Longest profile name, in bytes of UTF-8 (an accented letter takes two).
constexpr size_t kNameMaxBytes = 24;

inline std::string trimName(const std::string& s) {
  const char* kSpace = " \t\r\n\v\f";
  const size_t begin = s.find_first_not_of(kSpace);
  if (begin == std::string::npos) return "";
  return s.substr(begin, s.find_last_not_of(kSpace) - begin + 1);
}

// Lower case for comparing names: A to Z and the accented capitals of
// Latin-1 (U+00C0 to U+00DE, in UTF-8 0xC3 0x80 to 0x9E, without the
// multiplication sign 0x97).
inline std::string foldName(const std::string& s) {
  std::string out = s;
  for (size_t i = 0; i < out.size(); i++) {
    const unsigned char c = static_cast<unsigned char>(out[i]);
    const bool ascii = c >= 'A' && c <= 'Z';
    const bool accented = i > 0 && static_cast<unsigned char>(out[i - 1]) == 0xC3 &&
                          c >= 0x80 && c <= 0x9E && c != 0x97;
    if (ascii || accented) out[i] = static_cast<char>(c + 0x20);
  }
  return out;
}

// Same name for the user: spaces around it and capitals do not matter.
inline bool sameName(const std::string& a, const std::string& b) {
  return foldName(trimName(a)) == foldName(trimName(b));
}

// The first maxBytes bytes of s, or less when that would cut a UTF-8
// character in half.
inline std::string cutName(const std::string& s, size_t maxBytes) {
  if (s.size() <= maxBytes) return s;
  size_t end = maxBytes;
  while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80) end--;
  return s.substr(0, end);
}

// The name to store for a profile (issue #233). A name that another profile
// already has gets a number: "Thuis" becomes "Thuis 2", then "Thuis 3". The
// text before the number is shortened when the result would be too long.
//
// names holds the stored names, self is the index of the profile that is
// saved, or -1 for a new one. A profile that keeps its own name keeps it as it
// is, also when an older firmware stored the same name twice.
inline std::string storedName(const std::string& wanted, const std::vector<std::string>& names,
                              int self = -1) {
  const std::string name = trimName(wanted);
  if (self >= 0 && static_cast<size_t>(self) < names.size() && name == trimName(names[self])) {
    return names[self];
  }
  const auto taken = [&](const std::string& candidate) {
    for (size_t i = 0; i < names.size(); i++) {
      if (static_cast<int>(i) != self && sameName(names[i], candidate)) return true;
    }
    return false;
  };
  if (name.empty() || !taken(name)) return name;

  // "Thuis 2" that is taken becomes "Thuis 3", not "Thuis 2 2". Only for the
  // numbers this function hands out, so "Kantoor 2026" is left alone.
  std::string base = name;
  unsigned number = 2;
  const size_t n = name.size();
  if (n > 2 && name[n - 2] == ' ' && name[n - 1] >= '2' && name[n - 1] <= '9') {
    base = name.substr(0, n - 2);
    number = static_cast<unsigned>(name[n - 1] - '0') + 1;
  }
  for (;; number++) {
    const std::string suffix = " " + std::to_string(number);
    const std::string candidate =
        trimName(cutName(base, kNameMaxBytes - suffix.size())) + suffix;
    if (!taken(candidate)) return candidate;
  }
}

}  // namespace profilecore
