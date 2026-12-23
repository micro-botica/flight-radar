#pragma once

// Pure rules for firmware updates over Wi-Fi (issue #25), free of Arduino so
// they can be tested on a PC: which uploaded file is accepted, and what a
// release version looks like. The web upload in ota_web.cpp uses them; an
// automatic update from GitHub Releases (#62) can reuse the version parsing.

#include <stddef.h>
#include <stdint.h>

#include <string>

namespace ota {

enum class Check {
  Ok,
  NotBin,      // File name does not end in .bin
  FullImage,   // The -full.bin release file, which is meant for address 0x0
  TooSmall,    // Empty or shorter than an app header
  TooLarge,    // Does not fit in the update partition
  NotAnApp,    // Not an ESP32 app image (no image or app description magic)
  WrongChip,   // An app for another chip than the ESP32-S3
};

// Start of an ESP32 app image: 24 bytes image header, 8 bytes header of the
// first segment, then the app description (esp_app_desc_t) with its magic.
constexpr size_t kHeaderBytes = 36;
constexpr uint8_t kImageMagic = 0xE9;
constexpr uint16_t kChipIdEsp32S3 = 9;
constexpr uint32_t kAppDescMagic = 0xABCD5432;

inline bool endsWith(const std::string& s, const char* suffix) {
  const std::string t(suffix);
  return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
}

inline std::string lower(const char* in) {
  std::string out = in != nullptr ? in : "";
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

// The release has flight-radar-vX.Y.Z-update.bin (the app only) and
// flight-radar-vX.Y.Z-full.bin (bootloader, partitions and app for address
// 0x0). Only the app may be written to the update partition. A local build's
// firmware.bin is accepted too.
inline Check checkFileName(const char* name) {
  const std::string n = lower(name);
  if (!endsWith(n, ".bin")) return Check::NotBin;
  if (endsWith(n, "-full.bin")) return Check::FullImage;
  return Check::Ok;
}

// Checks the first kHeaderBytes of the upload. This also catches a renamed
// full image: it starts with the bootloader, which has no app description.
inline Check checkHeader(const uint8_t* data, size_t len) {
  if (data == nullptr || len < kHeaderBytes) return Check::TooSmall;
  if (data[0] != kImageMagic) return Check::NotAnApp;
  const uint32_t magic = static_cast<uint32_t>(data[32]) | (static_cast<uint32_t>(data[33]) << 8) |
                         (static_cast<uint32_t>(data[34]) << 16) |
                         (static_cast<uint32_t>(data[35]) << 24);
  if (magic != kAppDescMagic) return Check::NotAnApp;
  const uint16_t chip = static_cast<uint16_t>(data[12] | (data[13] << 8));
  if (chip != kChipIdEsp32S3) return Check::WrongChip;
  return Check::Ok;
}

// Size of the file so far (or in total) against the free app partition.
inline Check checkSize(size_t size, size_t partitionSize) {
  if (size < kHeaderBytes) return Check::TooSmall;
  if (size > partitionSize) return Check::TooLarge;
  return Check::Ok;
}

// Shown on the error page of the web upload.
inline const char* errorText(Check c) {
  switch (c) {
    case Check::Ok: return "";
    case Check::NotBin: return "Choose a .bin file from the release.";
    case Check::FullImage:
      return "This is the -full.bin file. Choose the file that ends in -update.bin.";
    case Check::TooSmall: return "The file is empty or incomplete.";
    case Check::TooLarge: return "The file is too large for this board.";
    case Check::NotAnApp: return "This is not a Flight Radar firmware file.";
    case Check::WrongChip: return "This firmware is for another chip.";
  }
  return "";
}

// A release version: vMAJOR.MINOR.PATCH with an optional -suffix, as in the
// release workflow (for example v1.2.0 or v1.2.0-beta1).
struct Version {
  int major = 0;
  int minor = 0;
  int patch = 0;
  std::string pre;  // "beta1" for v1.2.0-beta1, empty for a normal release
};

namespace detail {
inline bool number(const std::string& s, size_t& pos, int& out) {
  const size_t start = pos;
  long v = 0;
  while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
    v = v * 10 + (s[pos] - '0');
    if (v > 100000) return false;
    pos++;
  }
  out = static_cast<int>(v);
  return pos > start;
}

inline bool preChar(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.';
}
}  // namespace detail

inline bool parseVersion(const std::string& s, Version& out) {
  Version v;
  size_t pos = 0;
  if (pos >= s.size() || s[pos] != 'v') return false;
  pos++;
  if (!detail::number(s, pos, v.major) || pos >= s.size() || s[pos++] != '.') return false;
  if (!detail::number(s, pos, v.minor) || pos >= s.size() || s[pos++] != '.') return false;
  if (!detail::number(s, pos, v.patch)) return false;
  if (pos < s.size()) {
    if (s[pos++] != '-' || pos >= s.size()) return false;
    for (size_t i = pos; i < s.size(); i++) {
      if (!detail::preChar(s[i])) return false;
    }
    v.pre = s.substr(pos);
  }
  out = v;
  return true;
}

// -1 when a is older than b, 0 when equal, 1 when newer. A pre-release is
// older than the normal release with the same number (v1.2.0-beta1 < v1.2.0);
// two pre-releases compare by their text.
inline int compareVersions(const Version& a, const Version& b) {
  if (a.major != b.major) return a.major < b.major ? -1 : 1;
  if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
  if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
  if (a.pre == b.pre) return 0;
  if (a.pre.empty()) return 1;
  if (b.pre.empty()) return -1;
  return a.pre < b.pre ? -1 : 1;
}

// The version in a release file name, for example "v1.2.0" from
// "flight-radar-v1.2.0-update.bin". False for other names such as a local
// build's firmware.bin.
inline bool versionFromFileName(const char* name, std::string& out) {
  const std::string prefix = "flight-radar-";
  const std::string suffix = "-update.bin";
  const std::string n = name != nullptr ? name : "";
  if (n.size() <= prefix.size() + suffix.size()) return false;
  if (n.compare(0, prefix.size(), prefix) != 0 || !endsWith(n, suffix.c_str())) return false;
  const std::string v = n.substr(prefix.size(), n.size() - prefix.size() - suffix.size());
  Version parsed;
  if (!parseVersion(v, parsed)) return false;
  out = v;
  return true;
}

}  // namespace ota
