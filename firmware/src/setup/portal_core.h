#pragma once

// Pure logic of the first-time setup portal (no hardware, runs on a PC).
// The device wraps it in SetupPortal (setup_portal.cpp), the native tests
// call it directly.

#include <stdint.h>

#include <algorithm>
#include <string>
#include <vector>

struct PortalNetwork {
  std::string ssid;
  int rssi = -100;
};

// What the user entered on the phone.
struct SetupResult {
  std::string ssid;
  std::string password;
  std::string postcode;
  std::string profileName;
};

namespace portal {

// "Radar-XXXX" with the last two bytes of the MAC address.
inline std::string apName(const uint8_t mac[6]) {
  static const char* kHex = "0123456789ABCDEF";
  std::string name = "Radar-";
  for (int i = 4; i < 6; i++) {
    name += kHex[mac[i] >> 4];
    name += kHex[mac[i] & 0x0F];
  }
  return name;
}

// Address of the access point. Deliberately not a private range such as
// 192.168.x.x: recent Android versions ignore a captive portal whose DNS
// answer is a private address, so the setup page would not open by itself.
constexpr uint8_t kApIp[4] = {4, 3, 2, 1};

// Dotted form of an IPv4 address, e.g. "4.3.2.1".
inline std::string ipToString(const uint8_t ip[4]) {
  std::string out;
  for (int i = 0; i < 4; i++) {
    if (i > 0) out += '.';
    out += std::to_string(ip[i]);
  }
  return out;
}

// Absolute URL of the setup page, used as the redirect target.
inline std::string portalUrl(const std::string& host) {
  return "http://" + host + "/";
}

// URLs that phones and computers fetch right after joining a network to
// check for internet access. Answering them with a redirect makes the
// system open the setup page by itself.
constexpr const char* kProbePaths[] = {
    "/generate_204",               // Android
    "/gen_204",                    // Android
    "/hotspot-detect.html",        // iOS and macOS
    "/library/test/success.html",  // older iOS
    "/connecttest.txt",            // Windows 10 and 11
    "/ncsi.txt",                   // older Windows
    "/redirect",                   // Windows
    "/canonical.html",             // Firefox
    "/success.txt",                // Firefox
};

inline bool isProbePath(const std::string& path) {
  for (const char* p : kProbePaths) {
    if (path == p) return true;
  }
  return false;
}

// Escapes a value for the WIFI: QR payload (\ ; , : " are special).
inline std::string escapeWifiField(const std::string& in) {
  std::string out;
  for (char c : in) {
    if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') out += '\\';
    out += c;
  }
  return out;
}

// Payload of the QR code that makes a phone join our access point: WPA with
// the given password, or an open network when the password is empty.
inline std::string wifiQrPayload(const std::string& ssid, const std::string& password) {
  if (password.empty()) return "WIFI:T:nopass;S:" + escapeWifiField(ssid) + ";;";
  return "WIFI:T:WPA;S:" + escapeWifiField(ssid) + ";P:" + escapeWifiField(password) + ";;";
}

// Password of the setup access point. Only lower case letters, so it is easy
// to type on a phone, and without i, l and o, which look like 1, I and 0.
// 23 letters, so 8 of them give about 36 bits of randomness: enough for a
// network that is only on for the few minutes of the setup.
constexpr const char* kApPasswordAlphabet = "abcdefghjkmnpqrstuvwxyz";
constexpr size_t kApPasswordLength = 8;

// Makes a password of `length` characters from `alphabet`, using `next`, a
// function that returns uniformly random 32-bit values (esp_random() on the
// board). Values that would make some characters more likely than others
// are drawn again. WPA2 needs 8 to 63 characters, so the length is kept in
// that range. Returns "" when the alphabet is empty.
template <typename Random>
std::string makePassword(Random&& next, size_t length = kApPasswordLength,
                         const char* alphabet = kApPasswordAlphabet) {
  const size_t n = alphabet == nullptr ? 0 : std::char_traits<char>::length(alphabet);
  if (n == 0) return "";
  if (length < 8) length = 8;
  if (length > 63) length = 63;
  // Largest multiple of n that fits in 32 bits: values from there up are
  // drawn again, so every character is equally likely.
  const uint64_t limit = (uint64_t{1} << 32) / n * n;
  std::string out;
  while (out.size() < length) {
    const uint64_t r = static_cast<uint32_t>(next());
    if (r >= limit) continue;
    out += alphabet[r % n];
  }
  return out;
}

// The password as shown on the screen: groups of four letters with a space
// between them, which is easier to read. The space is not typed.
inline std::string displayPassword(const std::string& password) {
  std::string out;
  for (size_t i = 0; i < password.size(); ++i) {
    if (i > 0 && i % 4 == 0) out += ' ';
    out += password[i];
  }
  return out;
}

// Signal bars 0..4 for the scan list.
inline int signalBars(int rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -65) return 3;
  if (rssi >= -75) return 2;
  if (rssi >= -85) return 1;
  return 0;
}

// Removes hidden and duplicate networks (keeping the strongest) and sorts
// by signal strength, strongest first.
inline std::vector<PortalNetwork> cleanScan(std::vector<PortalNetwork> in) {
  std::vector<PortalNetwork> out;
  for (const auto& n : in) {
    if (n.ssid.empty()) continue;
    auto it = std::find_if(out.begin(), out.end(), [&](const PortalNetwork& o) {
      return o.ssid == n.ssid;
    });
    if (it == out.end()) {
      out.push_back(n);
    } else if (n.rssi > it->rssi) {
      it->rssi = n.rssi;
    }
  }
  std::stable_sort(out.begin(), out.end(),
                   [](const PortalNetwork& a, const PortalNetwork& b) {
                     return a.rssi > b.rssi;
                   });
  return out;
}

// Keeps track of a scan for the network list. The scan runs in the background,
// so the screen and the setup page keep working. A scan that finds nothing or
// fails is tried again: right after "Instellen" the Wi-Fi manager may still be
// scanning, and switching the access point on can cut that scan short.
class PortalScan {
 public:
  static constexpr int kMaxAttempts = 3;
  // With a phone connected a scan took 8.4 s on the board.
  static constexpr uint32_t kTimeoutMs = 12000;
  static constexpr uint32_t kRetryMs = 1000;  // When the scan did not start

  // A new search. The caller starts a scan when update() asks for it.
  void begin() {
    active_ = true;
    attempts_ = 0;
    started_ = false;
    waitMs_ = 0;
  }
  void stop() { active_ = false; }
  bool active() const { return active_; }

  // True when a scan must start now; call started() with the outcome.
  bool shouldStart(uint32_t nowMs) const {
    return active_ && !started_ && (attempts_ == 0 || nowMs - sinceMs_ >= waitMs_);
  }
  void started(bool ok, uint32_t nowMs) {
    attempts_++;
    sinceMs_ = nowMs;
    started_ = ok;
    waitMs_ = kRetryMs;
    if (!ok && attempts_ >= kMaxAttempts) active_ = false;
  }

  // `found` is the number of networks, or negative while there is no result.
  // True when the result can be read: then the search is over.
  bool finished(int found, uint32_t nowMs) {
    if (!active_ || !started_) return false;
    if (found < 0 && nowMs - sinceMs_ < kTimeoutMs) return false;
    if (found <= 0 && attempts_ < kMaxAttempts) {
      started_ = false;  // Again
      sinceMs_ = nowMs;
      return false;
    }
    active_ = false;
    return found >= 0;
  }

 private:
  bool active_ = false;
  bool started_ = false;
  int attempts_ = 0;
  uint32_t sinceMs_ = 0;
  uint32_t waitMs_ = 0;
};

inline std::string trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

// Dutch postcode: 4 digits (not starting with 0), optional space, 2 letters.
// Returns the normalised form "1234 AB", or "" when invalid.
inline std::string normalizePostcode(const std::string& raw) {
  std::string s;
  for (char c : raw) {
    if (c != ' ') s += c;
  }
  if (s.size() != 6) return "";
  if (s[0] < '1' || s[0] > '9') return "";
  for (int i = 1; i < 4; i++) {
    if (s[i] < '0' || s[i] > '9') return "";
  }
  std::string letters;
  for (int i = 4; i < 6; i++) {
    char c = s[i];
    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
    if (c < 'A' || c > 'Z') return "";
    letters += c;
  }
  return s.substr(0, 4) + " " + letters;
}

// Validates the submitted form. Returns "" when fine, else a short error
// message for the user. On success `out` holds the cleaned values.
inline std::string validate(const SetupResult& in, SetupResult& out) {
  out = in;
  out.ssid = trim(in.ssid);
  out.profileName = trim(in.profileName);
  if (out.ssid.empty() || out.ssid.size() > 32) return "Choose a Wi-Fi network.";
  if (!out.password.empty() &&
      (out.password.size() < 8 || out.password.size() > 63)) {
    return "The password must be 8 to 63 characters.";
  }
  out.postcode = normalizePostcode(in.postcode);
  if (out.postcode.empty()) return "Enter a valid postcode, like 1234 AB.";
  if (out.profileName.empty()) out.profileName = "Home";
  if (out.profileName.size() > 24) return "The profile name is too long.";
  return "";
}

}  // namespace portal
