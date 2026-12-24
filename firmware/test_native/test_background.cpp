// Fetching in the background (issue #190): the time limit of one request and
// the jobs of the background task.
#include <stdio.h>

#include "../src/data/background_jobs.h"
#include "../src/data/fetch_budget.h"
#include "../src/data/weather_core.h"
#include "test_check.h"

using namespace fetchbudget;
using bgjobs::Board;
using bgjobs::Kind;
using bgjobs::Slot;

static void testDeadline() {
  puts("background: deadline of one request");
  const Deadline d(1000);
  CHECK(kAttemptMs == 8000);  // Style guide version 6
  CHECK(!d.expired(1000));
  CHECK(d.remainingMs(1000) == 8000);
  CHECK(d.remainingMs(3000) == 6000);
  CHECK(!d.expired(8999));
  CHECK(d.expired(9000));
  CHECK(d.remainingMs(9000) == 0);
  CHECK(d.remainingMs(90000) == 0);

  // Across the wrap of millis() after about 49 days.
  const Deadline wrap(0xFFFFF000u);
  CHECK(!wrap.expired(0x00000100u));
  CHECK(wrap.remainingMs(0x00000100u) == 8000 - 0x1100);
  CHECK(wrap.expired(0xFFFFF000u + 8000u));

  // An attempt that does not return in time still counts as over the limit.
  CHECK(!overdue(false, 60000));
  CHECK(!overdue(true, 7999));
  CHECK(overdue(true, 8000));

  // The internet check after a failed connection keeps the whole attempt
  // within 20 s, also with the slowest name lookup.
  CHECK(kTotalMs == 20000);
  CHECK(probeFits(0));
  CHECK(probeFits(kStageMs + 200));  // A connection that timed out
  CHECK(!probeFits(kAttemptMs));
  CHECK(!probeFits(14000));  // A slow name lookup before it
}

static void testStageTimeouts() {
  puts("background: stages share the time that is left");
  Timeouts t;
  // Full budget: every stage gets kStageMs.
  CHECK(stageTimeouts(8000, t));
  CHECK(t.connectMs == 2000);
  CHECK(t.handshakeS == 2);
  CHECK(t.readMs == 2000);

  // The stages never use more than three quarters of what is left, so the
  // body still has time and the request ends at the deadline.
  for (uint32_t left = kMinStartMs; left <= 20000; left += 125) {
    CHECK(stageTimeouts(left, t));
    CHECK(t.connectMs + t.handshakeS * 1000 + t.readMs <= left);
    CHECK(t.connectMs <= kStageMs && t.readMs <= kStageMs && t.handshakeS * 1000 <= kStageMs);
    CHECK(t.handshakeS >= 1);
  }

  // A slow DNS lookup left 4 s: shorter stages.
  CHECK(stageTimeouts(4000, t));
  CHECK(t.connectMs == 1000);
  CHECK(t.handshakeS == 1);
  CHECK(t.readMs == 1000);

  // Too little left to start at all.
  CHECK(!stageTimeouts(kMinStartMs - 1, t));
  CHECK(!stageTimeouts(0, t));
}

static void testBodyStep() {
  puts("background: reading the body stops at the deadline");
  // Bytes waiting: read them.
  CHECK(bodyStep(false, 100, true, 1000, 0) == BodyStep::Read);
  // Everything promised by Content-Length is in.
  CHECK(bodyStep(false, 0, true, 1000, 1000) == BodyStep::Done);
  CHECK(bodyStep(true, 0, true, 1000, 1000) == BodyStep::Done);
  CHECK(bodyStep(false, 0, true, 0, 0) == BodyStep::Done);  // Empty answer
  // The server connected and then says nothing: wait, until the deadline.
  CHECK(bodyStep(false, 0, true, 1000, 10) == BodyStep::Wait);
  CHECK(bodyStep(true, 0, true, 1000, 10) == BodyStep::TimedOut);
  CHECK(bodyStep(false, 0, true, -1, 10) == BodyStep::Wait);
  CHECK(bodyStep(true, 0, true, -1, 10) == BodyStep::TimedOut);
  // A server that keeps dripping bytes is stopped at the deadline too.
  CHECK(bodyStep(true, 5, true, -1, 10) == BodyStep::TimedOut);
  // Without Content-Length the answer ends when the server closes.
  CHECK(bodyStep(false, 0, false, -1, 500) == BodyStep::Done);
  // Closed before the promised length arrived.
  CHECK(bodyStep(false, 0, false, 1000, 500) == BodyStep::Cut);
  // Bytes still buffered after the server closed are read first.
  CHECK(bodyStep(false, 20, false, -1, 500) == BodyStep::Read);
}

static void testJobs() {
  puts("background: one job of each kind, one at a time");
  Board b;
  Kind k = Kind::Weather;
  CHECK(!b.start(k));  // Nothing asked
  CHECK(!b.busy(Kind::Postcode));

  CHECK(b.request(Kind::Weather));
  CHECK(!b.request(Kind::Weather));  // Already waiting: not asked twice
  CHECK(b.busy(Kind::Weather));
  CHECK(b.request(Kind::Postcode));
  CHECK(b.request(Kind::IpLocation));

  // The postcode goes first, then the IP location, then the weather.
  CHECK(b.start(k));
  CHECK(k == Kind::Postcode);
  CHECK(b.state(Kind::Postcode) == Slot::Running);
  // Never two at the same time.
  CHECK(!b.start(k));
  CHECK(k == Kind::Postcode);
  CHECK(!b.take(Kind::Postcode));  // Not done yet
  CHECK(!b.request(Kind::Postcode));

  b.finish(Kind::Postcode);
  CHECK(b.state(Kind::Postcode) == Slot::Done);
  CHECK(b.busy(Kind::Postcode));  // Until the loop takes the result
  CHECK(!b.request(Kind::Postcode));

  CHECK(b.start(k));
  CHECK(k == Kind::IpLocation);
  b.finish(Kind::IpLocation);
  CHECK(b.start(k));
  CHECK(k == Kind::Weather);

  CHECK(b.take(Kind::Postcode));
  CHECK(!b.take(Kind::Postcode));  // Only once
  CHECK(!b.busy(Kind::Postcode));
  CHECK(b.request(Kind::Postcode));  // Free again
  CHECK(!b.start(k));                // The weather still runs

  b.finish(Kind::Weather);
  b.finish(Kind::Weather);  // Twice does no harm
  CHECK(b.take(Kind::Weather));
  CHECK(b.take(Kind::IpLocation));
  b.finish(Kind::IpLocation);  // Not running: ignored
  CHECK(b.state(Kind::IpLocation) == Slot::Idle);
  CHECK(b.start(k));
  CHECK(k == Kind::Postcode);
}

static void testWeatherPlace() {
  puts("background: weather answer for the place that is still active");
  CHECK(weathercore::samePlace(52.3700f, 4.8900f, 52.3750f, 4.8950f));
  CHECK(!weathercore::samePlace(52.3700f, 4.8900f, 52.0900f, 5.1200f));
  CHECK(!weathercore::samePlace(52.3700f, 4.8900f, 52.3700f, 4.9100f));
}

void runBackgroundTests() {
  testDeadline();
  testStageTimeouts();
  testBodyStep();
  testJobs();
  testWeatherPlace();
}
