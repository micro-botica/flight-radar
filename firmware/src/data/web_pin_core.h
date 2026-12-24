#pragma once

// Pure rules for the PIN that protects the web pages of the board (issue
// #200), free of Arduino so they can be tested on a PC: what a PIN looks
// like, how PINs and session tokens are made from a random source, the limit
// on wrong attempts, the table of logged-in browsers and reading the session
// cookie. web_pin.cpp wires them to NVS, esp_random() and the WebServer.

#include <stddef.h>
#include <stdint.h>

#include <string>

namespace webpin {

constexpr size_t kPinLength = 6;
// Session token: 16 random bytes as 32 hex characters.
constexpr size_t kTokenBytes = 16;
constexpr size_t kTokenLength = 2 * kTokenBytes;
// A browser stays logged in for 30 days, or until the board restarts (the
// sessions live in RAM only).
constexpr uint32_t kSessionMs = 30UL * 24UL * 60UL * 60UL * 1000UL;
constexpr uint32_t kSessionSeconds = kSessionMs / 1000UL;
// Logged-in browsers kept at the same time. A new login past this replaces
// the oldest one, which then has to enter the PIN again.
constexpr size_t kSessionSlots = 4;
// Wrong PINs in a row before the page makes everyone wait.
constexpr int kMaxAttempts = 5;
constexpr uint32_t kLockMs = 60000;

constexpr const char* kCookieName = "frsession";

// A function that returns 32 random bits: esp_random() on the board, a fixed
// sequence in the tests.
using RandomFn = uint32_t (*)();

// Exactly six digits.
inline bool isValidPin(const std::string& pin) {
  if (pin.size() != kPinLength) return false;
  for (char c : pin) {
    if (c < '0' || c > '9') return false;
  }
  return true;
}

// The PIN without spaces: "482 913" is how the screen shows it.
inline std::string withoutSpaces(const std::string& typed) {
  std::string out;
  for (char c : typed) {
    if (c != ' ') out += c;
  }
  return out;
}

// A PIN that people try first: six equal digits, or a straight run up or down
// such as 123456 and 654321. A run may pass 9 and 0, as in 567890.
inline bool isEasyPin(const std::string& pin) {
  if (!isValidPin(pin)) return false;
  const int step = (pin[1] - pin[0] + 10) % 10;
  if (step != 0 && step != 1 && step != 9) return false;
  for (size_t i = 2; i < pin.size(); i++) {
    if ((pin[i] - pin[i - 1] + 10) % 10 != step) return false;
  }
  return true;
}

// Compares two strings in a time that does not depend on where they differ,
// so the answer time gives away nothing about the PIN or a token.
inline bool constantTimeEquals(const std::string& a, const std::string& b) {
  const size_t n = a.size() > b.size() ? a.size() : b.size();
  unsigned diff = a.size() == b.size() ? 0u : 1u;
  for (size_t i = 0; i < n; i++) {
    const unsigned char x = i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
    const unsigned char y = i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
    diff |= static_cast<unsigned>(x ^ y);
  }
  return diff == 0;
}

// A random six-digit PIN, 000000 to 999999. Values above the largest
// multiple of one million are drawn again, so every PIN is equally likely.
inline std::string makePin(RandomFn random) {
  constexpr uint32_t kRange = 1000000;
  constexpr uint32_t kLimit = (0xFFFFFFFFu / kRange) * kRange;
  uint32_t r = random();
  while (r >= kLimit) r = random();
  uint32_t v = r % kRange;
  std::string pin(kPinLength, '0');
  for (size_t i = kPinLength; i > 0; i--) {
    pin[i - 1] = static_cast<char>('0' + v % 10);
    v /= 10;
  }
  return pin;
}

// A random session token of kTokenLength lowercase hex characters.
inline std::string makeToken(RandomFn random) {
  static const char kHex[] = "0123456789abcdef";
  std::string token;
  token.reserve(kTokenLength);
  for (size_t i = 0; i < kTokenBytes; i += 4) {
    const uint32_t r = random();
    for (int b = 0; b < 4; b++) {
      const uint8_t byte = static_cast<uint8_t>(r >> (8 * b));
      token += kHex[byte >> 4];
      token += kHex[byte & 0x0F];
    }
  }
  return token;
}

// "Pincode 482 913" style grouping, for showing the PIN on screen.
inline std::string groupedPin(const std::string& pin) {
  if (!isValidPin(pin)) return "";
  return pin.substr(0, 3) + " " + pin.substr(3);
}

// Where to go after the PIN page: only a plain path on this board, such as
// "/edit" or "/update", never another site ("//evil", "http://...").
inline bool safeNextPath(const std::string& path) {
  if (path.empty() || path.size() > 64 || path[0] != '/') return false;
  if (path.size() > 1 && path[1] == '/') return false;
  for (char c : path) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                    c == '/' || c == '-' || c == '_' || c == '.';
    if (!ok) return false;
  }
  return true;
}

// The value of one cookie from a Cookie request header such as
// "a=1; frsession=abc; b=2". False when the cookie is not there.
inline bool cookieValue(const std::string& header, const char* name, std::string& out) {
  const std::string key = name != nullptr ? name : "";
  if (key.empty()) return false;
  size_t pos = 0;
  while (pos < header.size()) {
    while (pos < header.size() && (header[pos] == ' ' || header[pos] == ';')) pos++;
    size_t end = header.find(';', pos);
    if (end == std::string::npos) end = header.size();
    const size_t eq = header.find('=', pos);
    if (eq != std::string::npos && eq < end && eq - pos == key.size() &&
        header.compare(pos, key.size(), key) == 0) {
      size_t valueEnd = end;
      while (valueEnd > eq + 1 && header[valueEnd - 1] == ' ') valueEnd--;
      out = header.substr(eq + 1, valueEnd - eq - 1);
      return true;
    }
    pos = end;
  }
  return false;
}

// Counts wrong PINs. After kMaxAttempts in a row nobody can try for kLockMs,
// then there are kMaxAttempts new tries. One counter for all browsers: a
// guesser cannot get more tries by switching devices. Times are millis().
class AttemptLimiter {
 public:
  bool locked(uint32_t nowMs) const { return lockedAt_ != 0 && nowMs - lockedAt_ < kLockMs; }

  // Seconds left to wait, rounded up, 0 when not locked.
  uint32_t secondsLeft(uint32_t nowMs) const {
    if (!locked(nowMs)) return 0;
    return (kLockMs - (nowMs - lockedAt_) + 999) / 1000;
  }

  // A wrong PIN. Returns true when this attempt started the wait.
  bool fail(uint32_t nowMs) {
    if (lockedAt_ != 0 && !locked(nowMs)) {
      lockedAt_ = 0;
      failures_ = 0;
    }
    failures_++;
    if (failures_ < kMaxAttempts) return false;
    lockedAt_ = nowMs != 0 ? nowMs : 1;
    return true;
  }

  void succeed() {
    failures_ = 0;
    lockedAt_ = 0;
  }

  int failures() const { return failures_; }

 private:
  int failures_ = 0;
  uint32_t lockedAt_ = 0;  // 0 when not locked
};

// Result of a PIN typed on a web page.
enum class PinCheck {
  Ok,
  Wrong,
  Locked,   // too many wrong PINs, also when this attempt was the last one
  Invalid,  // not six digits: can never be right, so it is not an attempt
};

// Compares a typed PIN with the real one and counts wrong attempts. Every page
// that asks for the PIN uses this with the same limiter.
inline PinCheck checkPin(AttemptLimiter& limiter, const std::string& pin,
                         const std::string& typed, uint32_t nowMs) {
  if (limiter.locked(nowMs)) return PinCheck::Locked;
  const std::string digits = withoutSpaces(typed);
  if (!isValidPin(digits)) return PinCheck::Invalid;
  if (!constantTimeEquals(digits, pin)) {
    limiter.fail(nowMs);
    return limiter.locked(nowMs) ? PinCheck::Locked : PinCheck::Wrong;
  }
  limiter.succeed();
  return PinCheck::Ok;
}

// Result of the "Change PIN" form (issue #238).
enum class PinChange {
  Ok,
  NewInvalid,      // the new PIN is not six digits
  Different,       // the two new PINs are not the same
  TooEasy,         // see isEasyPin()
  CurrentInvalid,  // the current PIN is not six digits
  CurrentWrong,
  Locked,
  NotStored,  // writing to flash failed, the old PIN still works
};

// Checks the form. The new PIN comes first: a typing mistake there does not
// cost an attempt, and its message says nothing about the current PIN. On Ok
// newPin holds the six digits to store.
inline PinChange checkPinChange(AttemptLimiter& limiter, const std::string& pin,
                                const std::string& current, const std::string& wanted,
                                const std::string& repeated, uint32_t nowMs,
                                std::string& newPin) {
  if (limiter.locked(nowMs)) return PinChange::Locked;
  const std::string digits = withoutSpaces(wanted);
  if (!isValidPin(digits)) return PinChange::NewInvalid;
  if (digits != withoutSpaces(repeated)) return PinChange::Different;
  if (isEasyPin(digits)) return PinChange::TooEasy;
  switch (checkPin(limiter, pin, current, nowMs)) {
    case PinCheck::Ok: break;
    case PinCheck::Wrong: return PinChange::CurrentWrong;
    case PinCheck::Locked: return PinChange::Locked;
    case PinCheck::Invalid: return PinChange::CurrentInvalid;
  }
  newPin = digits;
  return PinChange::Ok;
}

// Logged-in browsers, by session token. Kept in RAM only.
class SessionTable {
 public:
  // Stores a new token. When all slots are taken the oldest login goes.
  void add(const std::string& token, uint32_t nowMs) {
    size_t slot = 0;
    for (size_t i = 0; i < kSessionSlots; i++) {
      if (!slots_[i].used) {
        slot = i;
        break;
      }
      if (nowMs - slots_[i].createdMs > nowMs - slots_[slot].createdMs) slot = i;
    }
    slots_[slot].used = true;
    slots_[slot].token = token;
    slots_[slot].createdMs = nowMs;
  }

  // True when the token belongs to a login that has not expired. Every slot
  // is compared, so the time does not tell which slot matched.
  bool valid(const std::string& token, uint32_t nowMs) const {
    if (token.size() != kTokenLength) return false;
    bool found = false;
    for (const Slot& s : slots_) {
      const bool match = constantTimeEquals(s.token, token);
      if (s.used && nowMs - s.createdMs < kSessionMs && match) found = true;
    }
    return found;
  }

  // Drops expired logins. Call regularly (each loop): millis() wraps after
  // 49.7 days, so a login must be dropped before its age could wrap around.
  void expire(uint32_t nowMs) {
    for (Slot& s : slots_) {
      if (s.used && nowMs - s.createdMs >= kSessionMs) s = Slot();
    }
  }

  void remove(const std::string& token) {
    for (Slot& s : slots_) {
      if (s.used && constantTimeEquals(s.token, token)) s = Slot();
    }
  }

  // Ends every login.
  void clear() {
    for (Slot& s : slots_) s = Slot();
  }

  size_t count() const {
    size_t n = 0;
    for (const Slot& s : slots_) n += s.used ? 1 : 0;
    return n;
  }

 private:
  struct Slot {
    bool used = false;
    std::string token;
    uint32_t createdMs = 0;
  };
  Slot slots_[kSessionSlots];
};

}  // namespace webpin
