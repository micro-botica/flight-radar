#pragma once

// Pure error handling shared by the online fetchers (issue #14): what went
// wrong with the last request, when to try again and how long the last good
// data stays usable. No hardware, runs on a PC. See docs/decisions.md,
// "Error handling for online data".

#include <stdint.h>

namespace fetchhealth {

// The state of a fetcher after its last attempt.
enum class State : uint8_t {
  Idle,         // Nothing to fetch yet (no location)
  Ok,           // The last request succeeded
  NoNetwork,    // Wi-Fi is down, no request was sent
  NoInternet,   // Wi-Fi is up, but the internet is not reachable (no DNS, no other server)
  Unreachable,  // Wi-Fi is up, but the server did not answer (DNS, TLS, timeout)
  ServerError,  // The server answered with an error code (not 429)
  RateLimited,  // HTTP 429: too many requests
  BadData,      // HTTP 200, but the answer could not be read
};

// Short English name for the serial log.
inline const char* stateName(State s) {
  switch (s) {
    case State::Idle: return "idle";
    case State::Ok: return "ok";
    case State::NoNetwork: return "no network";
    case State::NoInternet: return "no internet";
    case State::Unreachable: return "server unreachable";
    case State::ServerError: return "server error";
    case State::RateLimited: return "rate limited";
    case State::BadData: return "bad data";
  }
  return "?";
}

// True for the states where a request was tried and failed, or could not be
// sent: the screen has no fresh data because of a problem, not because
// there is nothing to show.
inline bool isFailure(State s) { return s != State::Idle && s != State::Ok; }

// The state for an answer. `httpCode` is what HTTPClient::GET() returned
// (negative when the connection failed), `dataOk` whether the body of a
// 200 answer was read.
inline State classify(int httpCode, bool dataOk) {
  if (httpCode <= 0) return State::Unreachable;
  if (httpCode == 429) return State::RateLimited;
  if (httpCode != 200) return State::ServerError;
  return dataOk ? State::Ok : State::BadData;
}

// A Retry-After or quota reset longer than this is not believed: the device
// tries again after a day at the latest (the adsb.lol quota, for example, is per day).
constexpr uint32_t kMaxRetryAfterMs = 24UL * 60UL * 60UL * 1000UL;
// After a 429 the device waits at least this long, also without Retry-After.
constexpr uint32_t kRateLimitMinMs = 60UL * 1000UL;

// Reads a Retry-After header in seconds ("120") and returns milliseconds,
// at most kMaxRetryAfterMs. Returns 0 when the header is missing, empty or
// an HTTP date (the date form is not used by the APIs we call; the normal
// backoff then applies).
inline uint32_t parseRetryAfterMs(const char* header) {
  if (header == nullptr) return 0;
  while (*header == ' ') header++;
  if (*header < '0' || *header > '9') return 0;
  uint32_t seconds = 0;
  for (; *header >= '0' && *header <= '9'; header++) {
    seconds = seconds * 10 + static_cast<uint32_t>(*header - '0');
    if (seconds >= kMaxRetryAfterMs / 1000) return kMaxRetryAfterMs;
  }
  while (*header == ' ') header++;
  if (*header != '\0') return 0;  // "Wed, 21 Oct 2026 07:28:00 GMT" or junk
  return seconds * 1000;
}

// Leading whole number of a header ("500, 500;w=86400" gives 500), or -1
// when the header is missing or does not start with a number.
inline long parseLeadingInt(const char* header) {
  if (header == nullptr) return -1;
  while (*header == ' ') header++;
  if (*header < '0' || *header > '9') return -1;
  long value = 0;
  for (; *header >= '0' && *header <= '9'; header++) {
    if (value < 100000000L) value = value * 10 + (*header - '0');
  }
  return value;
}

// The request quota a server reports in its x-ratelimit-* headers. adsb.lol
// without a key allows 500 requests per day per IP and answers with
// "x-ratelimit-limit: 500, 500;w=86400", "x-ratelimit-remaining: 290" and
// "x-ratelimit-reset: 10927" (seconds until the quota is full again). All
// headers are optional: adsb.fi sends none, and then nothing is known.
struct Quota {
  long limit = -1;      // -1: not reported
  long remaining = -1;  // -1: not reported
  uint32_t resetMs = 0; // 0: not reported

  bool known() const { return remaining >= 0; }
  bool exhausted() const { return remaining == 0; }
};

inline Quota parseQuota(const char* limit, const char* remaining, const char* reset) {
  Quota q;
  q.limit = parseLeadingInt(limit);
  q.remaining = parseLeadingInt(remaining);
  q.resetMs = parseRetryAfterMs(reset);
  return q;
}

// The state to schedule with after an answer: a good answer that used the
// last request of the quota counts as rate limited, so the next request
// waits for the reset instead of earning a 429.
inline State afterAnswer(State answer, const Quota& quota) {
  if (answer == State::Ok && quota.exhausted()) return State::RateLimited;
  return answer;
}

// How long the server asked us to wait: Retry-After when present, else the
// quota reset when the quota is used up or the answer was a 429. 0 when the
// server gave no hint (the normal backoff applies).
inline uint32_t waitHintMs(State scheduled, uint32_t retryAfterMs, const Quota& quota) {
  if (scheduled != State::RateLimited) return 0;
  if (retryAfterMs > 0) return retryAfterMs;
  return quota.resetMs;
}

// How often a fetcher asks, and how it backs off after failures.
struct Policy {
  uint32_t intervalMs;   // Normal refresh after a success
  uint32_t retryBaseMs;  // First retry after a failure
  uint32_t retryCapMs;   // Longest retry delay (before jitter)
  uint32_t minGapMs;     // Shortest time between two requests, also for a new place
  // Optional fixed retry delays (style guide version 6 for the aircraft:
  // 10 s, 30 s, 60 s, then the last one again and again). When set, they
  // replace the doubling and the jitter, so the countdown on the screen
  // shows round numbers.
  const uint32_t* retryStepsMs = nullptr;
  int retryStepCount = 0;
  // Wait after a 429 when the server gives no Retry-After (style guide
  // version 6: 2 min for the aircraft). 0: the normal backoff, at least
  // kRateLimitMinMs.
  uint32_t rateLimitNoHintMs = 0;
};

// Exponential backoff with a cap and jitter: retryBaseMs, then twice that,
// four times, ... up to retryCapMs. Each delay is shortened by a random part
// of at most a quarter, so devices that failed at the same moment do not all
// come back at the same moment. A 429 waits at least kRateLimitMinMs, and
// longer when the server asks for that with Retry-After.
class Backoff {
 public:
  explicit Backoff(const Policy& policy) : policy_(policy) {}

  void reset() { failures_ = 0; }
  int failures() const { return failures_; }

  // Delay before the next try after a failed attempt. `random` is any random
  // number (esp_random() on the board; 0 gives the full delay).
  uint32_t next(State result, uint32_t retryAfterMs, uint32_t random) {
    if (failures_ < 30) failures_++;
    uint32_t delay = policy_.retryBaseMs;
    if (policy_.retryStepsMs != nullptr && policy_.retryStepCount > 0) {
      const int step = failures_ <= policy_.retryStepCount ? failures_ - 1
                                                           : policy_.retryStepCount - 1;
      delay = policy_.retryStepsMs[step];
    } else {
      for (int i = 1; i < failures_ && delay < policy_.retryCapMs; i++) delay *= 2;
      if (delay > policy_.retryCapMs) delay = policy_.retryCapMs;
      delay -= random % (delay / 4 + 1);
    }
    if (result == State::RateLimited) {
      if (retryAfterMs == 0 && delay < policy_.rateLimitNoHintMs) delay = policy_.rateLimitNoHintMs;
      if (delay < kRateLimitMinMs) delay = kRateLimitMinMs;
      if (retryAfterMs > kMaxRetryAfterMs) retryAfterMs = kMaxRetryAfterMs;
      if (retryAfterMs > delay) delay = retryAfterMs;
    }
    return delay;
  }

 private:
  Policy policy_;
  int failures_ = 0;
};

// Decides when the next request is due: intervalMs after a success, the
// backoff delay after a failure. A new target (another place or range) is
// fetched at once, but never sooner than minGapMs after the previous request
// and never while the server asked us to wait (429). retryNow() does the same
// for the "Opnieuw" button of "Geen gegevens" (#14).
class Schedule {
 public:
  explicit Schedule(const Policy& policy) : policy_(policy), backoff_(policy) {}

  // `moved`: the target differs from the one of the last request.
  bool due(uint32_t now, bool moved) const {
    if (!started_) return true;
    const uint32_t since = now - last_;
    if ((moved || retryNow_) && !rateLimited_) return since >= policy_.minGapMs;
    return since >= wait_;
  }

  // The user asked to try again now: the next request is due as soon as
  // minGapMs has passed since the previous one. Ignored before the first
  // request and while rate limited (the server asked us to wait).
  void retryNow() {
    if (started_ && !rateLimited_) retryNow_ = true;
  }

  // Records the result of a request that ended at `now`.
  void fetched(uint32_t now, State result, uint32_t retryAfterMs, uint32_t random) {
    started_ = true;
    last_ = now;
    retryNow_ = false;
    rateLimited_ = result == State::RateLimited;
    if (result == State::Ok) {
      backoff_.reset();
      wait_ = policy_.intervalMs;
    } else {
      wait_ = backoff_.next(result, retryAfterMs, random);
    }
  }

  // The server asked us to wait (429 or an empty quota) and that wait still runs.
  bool rateLimited(uint32_t now) const { return rateLimited_ && retryInMs(now) > 0; }

  // Delay after the last request, and the time left until the next one.
  uint32_t waitMs() const { return wait_; }
  uint32_t retryInMs(uint32_t now) const {
    if (!started_) return 0;
    const uint32_t since = now - last_;
    const uint32_t wait = retryNow_ && policy_.minGapMs < wait_ ? policy_.minGapMs : wait_;
    return since >= wait ? 0 : wait - since;
  }
  int failures() const { return backoff_.failures(); }

 private:
  Policy policy_;
  Backoff backoff_;
  bool started_ = false;
  bool rateLimited_ = false;
  bool retryNow_ = false;
  uint32_t last_ = 0;
  uint32_t wait_ = 0;
};

// Remembers the state of a fetcher and when it last got good data, so the
// screen can keep showing that data for a while and drop it when it is too
// old. set() returns true when the state changed, for one log line per change.
// `gotData` is true when the attempt delivered good data; that is the case for
// Ok, and also for an answer that used the last request of the quota (state
// RateLimited, but the list itself is good).
class Health {
 public:
  bool set(State s, uint32_t now) { return set(s, now, s == State::Ok); }
  bool set(State s, uint32_t now, bool gotData) {
    if (gotData) {
      hasData_ = true;
      lastOk_ = now;
    }
    const bool changed = s != state_;
    state_ = s;
    return changed;
  }

  // The data belongs to a place that is no longer shown (new place).
  void forget() { hasData_ = false; }

  State state() const { return state_; }
  bool everOk() const { return hasData_; }
  uint32_t ageMs(uint32_t now) const { return hasData_ ? now - lastOk_ : 0; }

  // True while there is good data that is younger than `maxAgeMs`.
  bool fresh(uint32_t now, uint32_t maxAgeMs) const {
    return hasData_ && now - lastOk_ < maxAgeMs;
  }

 private:
  State state_ = State::Idle;
  bool hasData_ = false;
  uint32_t lastOk_ = 0;
};

}  // namespace fetchhealth
