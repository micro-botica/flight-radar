#pragma once

// Pure logic (no hardware, runs on a PC): how long one HTTPS request may take
// (issue #190). Every attempt ends within kAttemptMs, also when the server
// accepts the connection and then says nothing. The limit is 8 s (style
// guide version 6) for the whole attempt: connect, TLS and the answer.
//
// Arduino core 2.0.17 does not bound a request by itself: the TLS handshake
// waits up to 120 s by default, and HTTPClient keeps waiting for the body as
// long as the connection stays open. So the request is split into stages
// that each get a share of the time that is left, and the body is read in our
// own loop that stops at the deadline.

#include <stddef.h>
#include <stdint.h>

namespace fetchbudget {

// The longest one attempt may take, from the first DNS lookup to the last
// byte of the answer. One exception: the DNS lookup of the Arduino core
// cannot be cut short (it waits up to 15 s on a broken network); then the
// attempt gives up right after it. The screen must therefore not wait for
// a fetch to return: see overdue().
constexpr uint32_t kAttemptMs = 8000;
// The longest wait for one stage (connect, TLS handshake, the answer headers)
// when there is enough time left.
constexpr uint32_t kStageMs = 2000;
// With less time left than this after the DNS lookup, the request is not
// started: it could not finish anyway.
constexpr uint32_t kMinStartMs = 3000;

// An aircraft attempt without an answer also checks whether the internet works,
// with a connection to another server. The name lookup of that check can take
// kDnsMaxMs, so it only runs when the whole attempt then still ends within
// kTotalMs (issue #190). A refused or silent connection is known in time (at
// most kStageMs). Later failures got through to the server or its name
// server, so the internet worked and no check is needed.
constexpr uint32_t kTotalMs = 20000;
constexpr uint32_t kDnsMaxMs = 15000;
constexpr uint32_t kProbeConnectMs = 2500;
inline bool probeFits(uint32_t elapsedMs) {
  return elapsedMs + kDnsMaxMs + kProbeConnectMs <= kTotalMs;
}

// Counts down from the start of an attempt. Works across the wrap of millis().
class Deadline {
 public:
  explicit Deadline(uint32_t startMs, uint32_t limitMs = kAttemptMs)
      : start_(startMs), limit_(limitMs) {}

  uint32_t elapsedMs(uint32_t nowMs) const { return nowMs - start_; }
  bool expired(uint32_t nowMs) const { return elapsedMs(nowMs) >= limit_; }
  uint32_t remainingMs(uint32_t nowMs) const {
    const uint32_t used = elapsedMs(nowMs);
    return used >= limit_ ? 0 : limit_ - used;
  }

 private:
  uint32_t start_;
  uint32_t limit_;
};

// Time limits for the stages of one request, set on the HTTP client before
// it connects. connectMs + handshakeS * 1000 + readMs never exceeds the time
// that was left, so the body still has its share and the deadline holds.
struct Timeouts {
  uint32_t connectMs = 0;   // TCP connect (also the TLS socket timeout)
  uint32_t handshakeS = 0;  // TLS handshake, whole seconds (the core's unit)
  uint32_t readMs = 0;      // Waiting for the answer headers
};

// Splits `remainingMs` over the three stages: each gets at most kStageMs and
// at most a quarter of what is left (the last quarter is for the body).
// Returns false when too little time is left to start.
inline bool stageTimeouts(uint32_t remainingMs, Timeouts& out) {
  if (remainingMs < kMinStartMs) return false;
  uint32_t share = remainingMs / 4;
  if (share > kStageMs) share = kStageMs;
  out.connectMs = share;
  out.handshakeS = share / 1000;  // Rounded down, so it never adds time
  if (out.handshakeS == 0) out.handshakeS = 1;
  out.readMs = share;
  return true;
}

// True when an attempt that is still running has gone past the limit, so the
// screen can treat it as "no answer" without waiting for it to return.
// `fetching` tells whether an attempt runs, `forMs` how long it runs.
inline bool overdue(bool fetching, uint32_t forMs) { return fetching && forMs >= kAttemptMs; }

// One step of reading the body, decided from what the connection reports.
enum class BodyStep : uint8_t {
  Read,      // Bytes are waiting: read them
  Wait,      // Nothing yet, the connection is open: wait a moment
  Done,      // All bytes are in (or the server closed after sending them)
  TimedOut,  // The deadline passed before the answer was complete
  Cut,       // The server closed before the promised length arrived
};

// `expectedBytes` is the Content-Length, or -1 when the server did not send
// one (then the answer ends when the server closes the connection).
inline BodyStep bodyStep(bool expired, size_t available, bool connected, long expectedBytes,
                         size_t receivedBytes) {
  if (expectedBytes >= 0 && receivedBytes >= static_cast<size_t>(expectedBytes)) {
    return BodyStep::Done;
  }
  if (available > 0) return expired ? BodyStep::TimedOut : BodyStep::Read;
  if (!connected) return expectedBytes >= 0 ? BodyStep::Cut : BodyStep::Done;
  return expired ? BodyStep::TimedOut : BodyStep::Wait;
}

}  // namespace fetchbudget
