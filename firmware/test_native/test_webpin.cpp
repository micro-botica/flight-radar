// PIN for the web pages: PIN format, random PINs and tokens, the limit on
// wrong attempts, logged-in browsers and the session cookie.
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/data/web_pin_core.h"
#include "test_check.h"

namespace {

// Returns the values of `sequence` in turn, then repeats the last one.
const uint32_t* sequence = nullptr;
size_t sequenceLength = 0;
size_t sequenceIndex = 0;

uint32_t fakeRandom() {
  const uint32_t v = sequence[sequenceIndex < sequenceLength ? sequenceIndex : sequenceLength - 1];
  sequenceIndex++;
  return v;
}

void useRandom(const uint32_t* values, size_t count) {
  sequence = values;
  sequenceLength = count;
  sequenceIndex = 0;
}

}  // namespace

static void testPinFormat() {
  puts("a PIN is exactly six digits");
  CHECK(webpin::isValidPin("482913"));
  CHECK(webpin::isValidPin("000000"));
  CHECK(!webpin::isValidPin(""));
  CHECK(!webpin::isValidPin("48291"));
  CHECK(!webpin::isValidPin("4829130"));
  CHECK(!webpin::isValidPin("48291a"));
  CHECK(!webpin::isValidPin("482 913"));
  CHECK(webpin::groupedPin("482913") == "482 913");
  CHECK(webpin::groupedPin("12") == "");
}

static void testCompare() {
  puts("PINs and tokens are compared in full");
  CHECK(webpin::constantTimeEquals("482913", "482913"));
  CHECK(!webpin::constantTimeEquals("482913", "482914"));
  CHECK(!webpin::constantTimeEquals("482913", "48291"));
  CHECK(!webpin::constantTimeEquals("", "482913"));
  CHECK(webpin::constantTimeEquals("", ""));
}

static void testMakePin() {
  puts("random PINs have six digits, with leading zeros");
  const uint32_t a[] = {482913};
  useRandom(a, 1);
  CHECK(webpin::makePin(fakeRandom) == "482913");
  const uint32_t b[] = {7};
  useRandom(b, 1);
  CHECK(webpin::makePin(fakeRandom) == "000007");
  const uint32_t c[] = {1000000u * 3u + 42u};
  useRandom(c, 1);
  CHECK(webpin::makePin(fakeRandom) == "000042");
  // Values in the uneven top part are drawn again.
  const uint32_t d[] = {0xFFFFFFFFu, 0xFFFFFFF0u, 123456u};
  useRandom(d, 3);
  CHECK(webpin::makePin(fakeRandom) == "123456");
  CHECK(sequenceIndex == 3);
}

static void testMakeToken() {
  puts("session tokens are 32 hex characters from 4 random words");
  const uint32_t r[] = {0x03020100u, 0x07060504u, 0x0B0A0908u, 0xFFEEDDCCu};
  useRandom(r, 4);
  const std::string t = webpin::makeToken(fakeRandom);
  CHECK(t.size() == webpin::kTokenLength);
  CHECK(t == "000102030405060708090a0bccddeeff");
  CHECK(sequenceIndex == 4);
}

static void testCookie() {
  puts("the session cookie is found in the Cookie header");
  std::string v;
  CHECK(webpin::cookieValue("frsession=abc", "frsession", v) && v == "abc");
  CHECK(webpin::cookieValue("a=1; frsession=abc; b=2", "frsession", v) && v == "abc");
  CHECK(webpin::cookieValue("a=1;frsession=xyz", "frsession", v) && v == "xyz");
  CHECK(webpin::cookieValue("frsession=", "frsession", v) && v.empty());
  CHECK(!webpin::cookieValue("xfrsession=abc", "frsession", v));
  CHECK(!webpin::cookieValue("frsessionx=abc", "frsession", v));
  CHECK(!webpin::cookieValue("a=frsession=abc", "frsession", v));
  CHECK(!webpin::cookieValue("", "frsession", v));
  CHECK(!webpin::cookieValue("frsession", "frsession", v));
  CHECK(webpin::cookieValue("a=1; frsession=abc ", "frsession", v) && v == "abc");
}

static void testNextPath() {
  puts("after the PIN only a page of the board itself opens");
  CHECK(webpin::safeNextPath("/"));
  CHECK(webpin::safeNextPath("/update"));
  CHECK(webpin::safeNextPath("/edit"));
  CHECK(!webpin::safeNextPath(""));
  CHECK(!webpin::safeNextPath("update"));
  CHECK(!webpin::safeNextPath("//evil.example"));
  CHECK(!webpin::safeNextPath("http://evil.example"));
  CHECK(!webpin::safeNextPath("/edit?i=1"));
  CHECK(!webpin::safeNextPath("/a\\b"));
  CHECK(!webpin::safeNextPath("/\r\nSet-Cookie:x"));
}

static void testLimiter() {
  puts("five wrong PINs make everyone wait 60 s");
  webpin::AttemptLimiter l;
  uint32_t t = 1000;
  for (int i = 0; i < webpin::kMaxAttempts - 1; i++) {
    CHECK(!l.fail(t));
    CHECK(!l.locked(t));
  }
  CHECK(l.fail(t));  // fifth wrong PIN
  CHECK(l.locked(t));
  CHECK(l.secondsLeft(t) == 60);
  CHECK(l.secondsLeft(t + 59001) == 1);
  CHECK(l.locked(t + webpin::kLockMs - 1));
  CHECK(!l.locked(t + webpin::kLockMs));
  CHECK(l.secondsLeft(t + webpin::kLockMs) == 0);
  // After the wait there are five new tries.
  t += webpin::kLockMs;
  CHECK(!l.fail(t));
  CHECK(l.failures() == 1);
  // A right PIN starts counting again.
  l.fail(t);
  l.succeed();
  CHECK(l.failures() == 0);
  CHECK(!l.locked(t));
  // A lock at millis() 0 still counts as a lock.
  webpin::AttemptLimiter z;
  for (int i = 0; i < webpin::kMaxAttempts; i++) z.fail(0);
  CHECK(z.locked(5));
  // Across the millis() wrap.
  webpin::AttemptLimiter w;
  for (int i = 0; i < webpin::kMaxAttempts; i++) w.fail(0xFFFFFFF0u);
  CHECK(w.locked(0x10u));
}

static void testSessions() {
  puts("logged-in browsers: valid for 30 days, oldest goes when full");
  const std::string a(webpin::kTokenLength, 'a');
  const std::string b(webpin::kTokenLength, 'b');
  const std::string c(webpin::kTokenLength, 'c');
  const std::string d(webpin::kTokenLength, 'd');
  const std::string e(webpin::kTokenLength, 'e');
  webpin::SessionTable s;
  CHECK(!s.valid(a, 0));
  CHECK(!s.valid("", 0));
  s.add(a, 100);
  CHECK(s.valid(a, 100));
  CHECK(!s.valid(b, 100));
  CHECK(!s.valid(std::string(webpin::kTokenLength, '\0'), 100));  // empty slot never matches
  CHECK(s.valid(a, 100 + webpin::kSessionMs - 1));
  CHECK(!s.valid(a, 100 + webpin::kSessionMs));
  s.add(b, 200);
  s.add(c, 300);
  s.add(d, 400);
  CHECK(s.count() == webpin::kSessionSlots);
  s.add(e, 500);  // full: the oldest (a) goes
  CHECK(!s.valid(a, 500));
  CHECK(s.valid(b, 500) && s.valid(e, 500));
  s.remove(b);
  CHECK(!s.valid(b, 500));
  CHECK(s.count() == webpin::kSessionSlots - 1);
  // expire() drops logins older than 30 days before millis() could wrap.
  s.expire(300 + webpin::kSessionMs);
  CHECK(!s.valid(c, 300 + webpin::kSessionMs));
  CHECK(s.valid(d, 300 + webpin::kSessionMs));
  CHECK(s.count() == 2);
}

static void testEasyPin() {
  puts("a chosen PIN must not be six equal digits or a straight run");
  for (const char* pin : {"000000", "777777", "999999", "123456", "012345", "456789", "654321",
                          "543210", "987654", "567890", "098765"}) {
    CHECK(webpin::isEasyPin(pin));
  }
  for (const char* pin : {"482913", "123457", "123465", "112233", "121212", "000001", "135790"}) {
    CHECK(!webpin::isEasyPin(pin));
  }
  CHECK(!webpin::isEasyPin(""));
  CHECK(!webpin::isEasyPin("11111"));
}

static void testCheckPin() {
  puts("a typed PIN may have spaces, only a wrong one counts as an attempt");
  using webpin::PinCheck;
  webpin::AttemptLimiter l;
  CHECK(webpin::checkPin(l, "482913", "482913", 1) == PinCheck::Ok);
  CHECK(webpin::checkPin(l, "482913", " 482 913 ", 1) == PinCheck::Ok);
  CHECK(webpin::checkPin(l, "482913", "48291", 1) == PinCheck::Invalid);
  CHECK(webpin::checkPin(l, "482913", "", 1) == PinCheck::Invalid);
  CHECK(l.failures() == 0);
  CHECK(webpin::checkPin(l, "482913", "482914", 1) == PinCheck::Wrong);
  CHECK(l.failures() == 1);
  // Before begin() there is no PIN: nothing matches.
  CHECK(webpin::checkPin(l, "", "", 1) == PinCheck::Invalid);
}

static void testPinChange() {
  puts("change PIN: new PIN twice, not too easy, with the current PIN");
  using webpin::PinChange;
  const std::string pin = "482913";
  webpin::AttemptLimiter l;
  std::string out;
  const auto change = [&](const char* current, const char* wanted, const char* repeated,
                          uint32_t now) {
    return webpin::checkPinChange(l, pin, current, wanted, repeated, now, out);
  };
  CHECK(change("482913", "", "", 1) == PinChange::NewInvalid);
  CHECK(change("482913", "70518", "70518", 1) == PinChange::NewInvalid);
  CHECK(change("482913", "70518a", "70518a", 1) == PinChange::NewInvalid);
  CHECK(change("482913", "705182", "705183", 1) == PinChange::Different);
  CHECK(change("482913", "123 456", "123456", 1) == PinChange::TooEasy);
  CHECK(change("4829", "705182", "705182", 1) == PinChange::CurrentInvalid);
  // A mistake in the new PIN says nothing about the current one and is not
  // an attempt.
  CHECK(change("111112", "705182", "705183", 1) == PinChange::Different);
  CHECK(l.failures() == 0);
  CHECK(out.empty());

  CHECK(change("482 913", "705 182", "705182", 1) == PinChange::Ok);
  CHECK(out == "705182");
}

static void testPinChangeLock() {
  puts("wrong current PINs and wrong logins count for the same limit");
  using webpin::PinChange;
  using webpin::PinCheck;
  const std::string pin = "482913";
  webpin::AttemptLimiter l;
  std::string out;
  const uint32_t t = 1000;
  for (int i = 0; i < 2; i++) CHECK(webpin::checkPin(l, pin, "111112", t) == PinCheck::Wrong);
  for (int i = 0; i < 2; i++) {
    CHECK(webpin::checkPinChange(l, pin, "111112", "705182", "705182", t, out) ==
          PinChange::CurrentWrong);
  }
  CHECK(webpin::checkPinChange(l, pin, "111112", "705182", "705182", t, out) ==
        PinChange::Locked);
  // Now the right PIN is refused too, on both pages.
  CHECK(webpin::checkPinChange(l, pin, pin, "705182", "705182", t + 1, out) == PinChange::Locked);
  CHECK(webpin::checkPin(l, pin, pin, t + 1) == PinCheck::Locked);
  CHECK(out.empty());
  CHECK(webpin::checkPinChange(l, pin, pin, "705182", "705182", t + webpin::kLockMs, out) ==
        PinChange::Ok);
  CHECK(l.failures() == 0);
}

static void testClearSessions() {
  puts("after a change only the new login is left");
  const std::string a(webpin::kTokenLength, 'a');
  const std::string b(webpin::kTokenLength, 'b');
  const std::string c(webpin::kTokenLength, 'c');
  webpin::SessionTable s;
  s.add(a, 100);
  s.add(b, 200);
  s.clear();
  CHECK(s.count() == 0);
  s.add(c, 300);
  CHECK(!s.valid(a, 300) && !s.valid(b, 300));
  CHECK(s.valid(c, 300));
}

void runWebPinTests() {
  testPinFormat();
  testCompare();
  testMakePin();
  testMakeToken();
  testCookie();
  testNextPath();
  testLimiter();
  testSessions();
  testEasyPin();
  testCheckPin();
  testPinChange();
  testPinChangeLock();
  testClearSessions();
}
