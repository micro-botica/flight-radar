// Error handling of the online fetchers (issue #14): states, Retry-After,
// the adsb.lol quota headers, backoff and how long data stays fresh.
#include <stdio.h>
#include <string.h>

#include "../src/data/fetch_health.h"
#include "test_check.h"

using namespace fetchhealth;

static void testClassify() {
  puts("fetch health: answers become states");
  CHECK(classify(200, true) == State::Ok);
  CHECK(classify(200, false) == State::BadData);
  CHECK(classify(429, false) == State::RateLimited);
  CHECK(classify(500, false) == State::ServerError);
  CHECK(classify(503, false) == State::ServerError);
  CHECK(classify(404, false) == State::ServerError);
  CHECK(classify(-1, false) == State::Unreachable);  // HTTPClient: connection refused
  CHECK(classify(-11, false) == State::Unreachable); // HTTPClient: read timeout
  CHECK(!isFailure(State::Idle));
  CHECK(!isFailure(State::Ok));
  CHECK(isFailure(State::NoNetwork));
  CHECK(isFailure(State::NoInternet));
  CHECK(isFailure(State::RateLimited));
  CHECK(strcmp(stateName(State::RateLimited), "rate limited") == 0);
  CHECK(strcmp(stateName(State::NoNetwork), "no network") == 0);
  CHECK(strcmp(stateName(State::NoInternet), "no internet") == 0);
}

static void testHeaders() {
  puts("fetch health: Retry-After and quota headers");
  CHECK(parseRetryAfterMs(nullptr) == 0);
  CHECK(parseRetryAfterMs("") == 0);
  CHECK(parseRetryAfterMs("120") == 120000);
  CHECK(parseRetryAfterMs(" 5 ") == 5000);
  CHECK(parseRetryAfterMs("Wed, 21 Oct 2026 07:28:00 GMT") == 0);  // Date form: backoff
  CHECK(parseRetryAfterMs("12abc") == 0);
  CHECK(parseRetryAfterMs("999999999") == kMaxRetryAfterMs);  // Capped at a day

  CHECK(parseLeadingInt("500, 500;w=86400") == 500);
  CHECK(parseLeadingInt("0") == 0);
  CHECK(parseLeadingInt("") == -1);
  CHECK(parseLeadingInt(nullptr) == -1);

  // Real headers of an adsb.lol answer without a key.
  Quota q = parseQuota("500, 500;w=86400", "290", "10927");
  CHECK(q.limit == 500);
  CHECK(q.remaining == 290);
  CHECK(q.resetMs == 10927000u);
  CHECK(q.known());
  CHECK(!q.exhausted());
  CHECK(afterAnswer(State::Ok, q) == State::Ok);
  CHECK(waitHintMs(State::Ok, 0, q) == 0);

  // The last request of the day: the list is good, but wait for the reset.
  q = parseQuota("500, 500;w=86400", "0", "3600");
  CHECK(q.exhausted());
  CHECK(afterAnswer(State::Ok, q) == State::RateLimited);
  CHECK(waitHintMs(State::RateLimited, 0, q) == 3600000u);
  CHECK(waitHintMs(State::RateLimited, 90000, q) == 90000u);  // Retry-After wins

  // No headers (another server): nothing known, nothing changes.
  q = parseQuota("", "", "");
  CHECK(!q.known());
  CHECK(!q.exhausted());
  CHECK(afterAnswer(State::Ok, q) == State::Ok);
  CHECK(afterAnswer(State::ServerError, q) == State::ServerError);
  CHECK(waitHintMs(State::RateLimited, 0, q) == 0);
}

static void testBackoff() {
  puts("fetch health: exponential backoff with cap, jitter and 429");
  const Policy policy = {10000, 10000, 300000, 2000};
  Backoff b(policy);
  CHECK(b.next(State::Unreachable, 0, 0) == 10000);
  CHECK(b.next(State::Unreachable, 0, 0) == 20000);
  CHECK(b.next(State::ServerError, 0, 0) == 40000);
  CHECK(b.next(State::ServerError, 0, 0) == 80000);
  CHECK(b.next(State::ServerError, 0, 0) == 160000);
  CHECK(b.next(State::ServerError, 0, 0) == 300000);  // Cap
  for (int i = 0; i < 50; i++) b.next(State::ServerError, 0, 0);
  CHECK(b.next(State::ServerError, 0, 0) == 300000);  // Stays at the cap, no overflow
  // Jitter takes off at most a quarter, never more.
  for (uint32_t r = 0; r < 200000; r += 997) {
    const uint32_t d = b.next(State::ServerError, 0, r);
    CHECK(d <= 300000 && d >= 225000);
  }
  b.reset();
  CHECK(b.failures() == 0);
  // 429: at least a minute, also when the backoff step is shorter.
  CHECK(b.next(State::RateLimited, 0, 0) == kRateLimitMinMs);
  b.reset();
  // 429 with Retry-After: wait as long as the server asks.
  CHECK(b.next(State::RateLimited, 600000, 0) == 600000);
  // But never longer than a day.
  CHECK(b.next(State::RateLimited, 0xFFFFFFFFu, 0) == kMaxRetryAfterMs);
}

static void testSchedule() {
  puts("fetch health: schedule never hammers the server");
  const Policy policy = {10000, 10000, 300000, 2000};
  Schedule s(policy);
  CHECK(s.due(0, false));
  CHECK(s.due(0, true));
  s.fetched(1000, State::Ok, 0, 0);
  CHECK(s.retryInMs(1000) == 10000);
  CHECK(!s.due(1000 + 9999, false));
  CHECK(s.due(1000 + 10000, false));
  CHECK(!s.due(1000 + 1999, true));  // New target, but too soon after the last request
  CHECK(s.due(1000 + 2000, true));
  // A run of failures: the waits grow, a new target still goes after the gap.
  uint32_t now = 20000;
  uint32_t last = 0;
  for (int i = 0; i < 8; i++) {
    s.fetched(now, State::Unreachable, 0, 0);
    CHECK(s.waitMs() >= last);
    last = s.waitMs();
    CHECK(!s.due(now + 1000, false));
    CHECK(s.due(now + 2000, true));
    now += s.waitMs();
  }
  CHECK(s.failures() == 8);
  CHECK(s.waitMs() == 300000);
  // Rate limited until the quota reset; no shortcut for a new target.
  s.fetched(now, State::RateLimited, 3600000, 0);
  CHECK(!s.due(now + 2000, true));
  CHECK(!s.due(now + 3599999, false));
  CHECK(s.due(now + 3600000, true));
  CHECK(s.retryInMs(now + 600000) == 3000000);
  // A success resets everything.
  s.fetched(now, State::Ok, 0, 0);
  CHECK(s.failures() == 0);
  CHECK(s.waitMs() == 10000);
}

static void testHealth() {
  puts("fetch health: state changes and stale data");
  Health h;
  CHECK(h.state() == State::Idle);
  CHECK(!h.everOk());
  CHECK(!h.fresh(0, 30000));
  CHECK(!h.set(State::Idle, 0));  // No change, no log line
  CHECK(h.set(State::NoNetwork, 100));
  CHECK(!h.set(State::NoNetwork, 200));
  CHECK(h.set(State::Ok, 1000));
  CHECK(h.everOk());
  CHECK(h.fresh(1000 + 29999, 30000));
  CHECK(!h.fresh(1000 + 30000, 30000));
  CHECK(h.ageMs(5000) == 4000);
  // Failures keep the last good data and its age.
  CHECK(h.set(State::Unreachable, 2000));
  CHECK(h.everOk());
  CHECK(h.ageMs(5000) == 4000);
  // The last request of the quota: rate limited, but the data is new.
  CHECK(h.set(State::RateLimited, 8000, true));
  CHECK(h.ageMs(9000) == 1000);
  // Another place: the data no longer counts.
  h.forget();
  CHECK(!h.everOk());
  CHECK(!h.fresh(9000, 30000));
  // millis() wraps.
  h.set(State::Ok, 0xFFFFF000u);
  CHECK(h.fresh(0x00001000u, 30000));
}

void runFetchHealthTests() {
  testClassify();
  testHeaders();
  testBackoff();
  testSchedule();
  testHealth();
}
