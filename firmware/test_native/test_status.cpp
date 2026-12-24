// Status screens: which one shows (setup, connecting, no Wi-Fi) and their texts.
#include <stdio.h>

#include <string>

#include "../src/ui/status_logic.h"
#include "test_check.h"

namespace {

StatusInput wifiIn(WifiState state, const char* ssid = "", uint32_t retryInMs = 0) {
  StatusInput in;
  in.wifi.state = state;
  in.wifi.ssid = ssid;
  in.wifi.retryInMs = retryInMs;
  return in;
}

// One failed attempt: a scan that finds nothing.
StatusView failOnce(StatusTracker& t, uint32_t& now) {
  t.update(wifiIn(WifiState::Scanning), now);
  now += 1000;
  return t.update(wifiIn(WifiState::NoNetwork, "", 2000), now);
}

}  // namespace

static void testNothingBeforeBeginOrWhenConnected() {
  puts("no status screen before Wi-Fi starts or while connected");
  StatusTracker t;
  CHECK(t.update(wifiIn(WifiState::Idle), 0).kind == StatusKind::None);
  CHECK(t.update(wifiIn(WifiState::Connected, "home"), 100).kind == StatusKind::None);
}

static void testUpdatingText() {
  puts("the update screen shows a percentage");
  StatusView v;
  CHECK(statuslogic::percentText(v) == "0%");
  v.percent = 100;
  CHECK(statuslogic::percentText(v) == "100%");
}

static void testSetupWins() {
  puts("the setup portal always shows the setup screen");
  StatusTracker t;
  StatusInput in = wifiIn(WifiState::Idle);
  in.setupActive = true;
  CHECK(t.update(in, 0).kind == StatusKind::Setup);
  in.wifi.state = WifiState::NoNetwork;
  CHECK(t.update(in, 100).kind == StatusKind::Setup);
}

static void testSetupStartsOver() {
  puts("after setup from no Wi-Fi it shows connecting again, without the old network");
  StatusTracker t;
  uint32_t now = 0;
  t.update(wifiIn(WifiState::Connecting, "Oud netwerk"), now);
  for (int i = 0; i < StatusTracker::kMaxAttempts; i++) failOnce(t, now);
  StatusInput setup = wifiIn(WifiState::NoNetwork);
  CHECK(t.update(setup, now).kind == StatusKind::NoWifi);
  setup.setupActive = true;
  CHECK(t.update(setup, now + 100).kind == StatusKind::Setup);
  // Setup saved: the Wi-Fi manager starts scanning with the new network.
  StatusView v = t.update(wifiIn(WifiState::Scanning), now + 60000);
  CHECK(v.kind == StatusKind::Connecting);
  CHECK(v.attempt == 1);
  CHECK(statuslogic::connectingNetwork(v) == "Zoeken naar je netwerk");
  v = t.update(wifiIn(WifiState::Connecting, "Thuisnetwerk"), now + 61000);
  CHECK(v.kind == StatusKind::Connecting);
  CHECK(statuslogic::connectingNetwork(v) == "Thuisnetwerk");
  CHECK(t.update(wifiIn(WifiState::Connected, "Thuisnetwerk"), now + 62000).kind ==
        StatusKind::None);
}

static void testConnectingAtStart() {
  puts("connecting shows at once at start, with the network and attempt");
  StatusTracker t;
  StatusView v = t.update(wifiIn(WifiState::Scanning), 0);
  CHECK(v.kind == StatusKind::Connecting);
  CHECK(v.attempt == 1);
  CHECK(statuslogic::connectingNetwork(v) == "Zoeken naar je netwerk");
  v = t.update(wifiIn(WifiState::Connecting, "Thuisnetwerk"), 500);
  CHECK(v.kind == StatusKind::Connecting);
  CHECK(statuslogic::connectingNetwork(v) == "Thuisnetwerk");
  CHECK(statuslogic::attemptText(v) == "Poging 1 van 3");
  CHECK(t.update(wifiIn(WifiState::Connected, "Thuisnetwerk"), 1500).kind == StatusKind::None);
}

static void testNoWifiAfterThreeFailures() {
  puts("three failed attempts turn connecting into no Wi-Fi");
  StatusTracker t;
  uint32_t now = 0;
  // A join that times out remembers the network name.
  t.update(wifiIn(WifiState::Connecting, "Thuisnetwerk"), now);
  now += 15000;
  StatusView v = t.update(wifiIn(WifiState::Disconnected, "Thuisnetwerk", 2000), now);
  CHECK(v.kind == StatusKind::Connecting);
  CHECK(v.attempt == 2);
  // Waiting in the same state does not count again.
  v = t.update(wifiIn(WifiState::Disconnected, "Thuisnetwerk", 1000), now + 1000);
  CHECK(v.attempt == 2);
  v = failOnce(t, now);
  CHECK(v.kind == StatusKind::Connecting);
  CHECK(v.attempt == 3);
  v = failOnce(t, now);
  CHECK(v.kind == StatusKind::NoWifi);
  CHECK(v.ssid == "Thuisnetwerk");
  CHECK(v.retryInMs == 2000);
  CHECK(!v.retrying);
  // A new automatic attempt keeps "Geen wifi" on screen, no flashing back.
  v = t.update(wifiIn(WifiState::Scanning), now + 2000);
  CHECK(v.kind == StatusKind::NoWifi);
  CHECK(v.retrying);
  v = t.update(wifiIn(WifiState::Connecting, "Thuisnetwerk"), now + 3000);
  CHECK(v.kind == StatusKind::NoWifi);
  // Connected again: the screen goes away by itself.
  CHECK(t.update(wifiIn(WifiState::Connected, "Thuisnetwerk"), now + 4000).kind ==
        StatusKind::None);
}

static void testRetryStartsCountingAgain() {
  puts("Opnieuw shows connecting again with attempt 1");
  StatusTracker t;
  uint32_t now = 0;
  for (int i = 0; i < StatusTracker::kMaxAttempts; i++) failOnce(t, now);
  CHECK(t.update(wifiIn(WifiState::NoNetwork), now).kind == StatusKind::NoWifi);
  t.retry();
  StatusView v = t.update(wifiIn(WifiState::Scanning), now + 10);
  CHECK(v.kind == StatusKind::Connecting);
  CHECK(v.attempt == 1);
}

static void testShortDropIsHidden() {
  puts("a short drop shows nothing, a long one shows connecting");
  StatusTracker t;
  t.update(wifiIn(WifiState::Connected, "home"), 0);
  uint32_t now = 1000;
  CHECK(t.update(wifiIn(WifiState::Disconnected), now).kind == StatusKind::None);
  CHECK(t.update(wifiIn(WifiState::Scanning), now + 3000).kind == StatusKind::None);
  CHECK(t.update(wifiIn(WifiState::Connecting, "home"), now + 4000).kind == StatusKind::None);
  CHECK(t.update(wifiIn(WifiState::Connected, "home"), now + 6000).kind == StatusKind::None);

  // Lost again, and not back within the grace period.
  now = 20000;
  CHECK(t.update(wifiIn(WifiState::Disconnected), now).kind == StatusKind::None);
  StatusView v = t.update(wifiIn(WifiState::Scanning), now + StatusTracker::kLostGraceMs - 1);
  CHECK(v.kind == StatusKind::None);
  v = t.update(wifiIn(WifiState::Scanning), now + StatusTracker::kLostGraceMs);
  CHECK(v.kind == StatusKind::Connecting);
  CHECK(v.ssid == "home");
  // Once shown, it stays until connected, also when the state changes.
  v = t.update(wifiIn(WifiState::Connecting, "home"), now + StatusTracker::kLostGraceMs + 500);
  CHECK(v.kind == StatusKind::Connecting);
}

static void testLongDropCountsFailuresDuringGrace() {
  puts("attempts that fail during the grace period still count");
  StatusTracker t;
  t.update(wifiIn(WifiState::Connected, "home"), 0);
  uint32_t now = 100;
  t.update(wifiIn(WifiState::Disconnected), now);
  for (int i = 0; i < StatusTracker::kMaxAttempts; i++) {
    CHECK(failOnce(t, now).kind == StatusKind::None);
  }
  CHECK(t.update(wifiIn(WifiState::NoNetwork), 100 + StatusTracker::kLostGraceMs).kind ==
        StatusKind::NoWifi);
}

static void testTexts() {
  puts("texts on the no Wi-Fi screen");
  StatusView v;
  v.kind = StatusKind::NoWifi;
  v.ssid = "Thuisnetwerk";
  v.retryInMs = 60000;
  CHECK(statuslogic::noWifiText(v) ==
        "Thuisnetwerk is niet bereikbaar.\nNieuwe poging over 1 minuut.");
  v.retryInMs = 7200;
  CHECK(statuslogic::noWifiText(v) ==
        "Thuisnetwerk is niet bereikbaar.\nNieuwe poging over 8 seconden.");
  v.retryInMs = 300;
  CHECK(statuslogic::noWifiText(v) ==
        "Thuisnetwerk is niet bereikbaar.\nNieuwe poging over 1 seconde.");
  v.retrying = true;
  CHECK(statuslogic::noWifiText(v) ==
        "Thuisnetwerk is niet bereikbaar.\nBezig met een nieuwe poging.");
  v.ssid = "";
  CHECK(statuslogic::noWifiText(v) ==
        "Geen bekend netwerk gevonden.\nBezig met een nieuwe poging.");

  CHECK(statuslogic::lastConnectedText(v).empty());
  v.lastConnectedMinute = 14 * 60 + 2;
  CHECK(statuslogic::lastConnectedText(v) == "Laatst verbonden om 14:02");
}

static void testRemembersLastConnectedTime() {
  puts("remembers the time of the last connection");
  StatusTracker t;
  StatusInput in = wifiIn(WifiState::Connected, "home");
  in.minuteOfDay = 8 * 60 + 30;
  t.update(in, 0);
  in.minuteOfDay = 9 * 60 + 15;
  t.update(in, 1000);
  StatusInput lost = wifiIn(WifiState::Disconnected);
  lost.minuteOfDay = 9 * 60 + 20;
  CHECK(t.update(lost, 2000).lastConnectedMinute == 9 * 60 + 15);
}

void runStatusTests() {
  testNothingBeforeBeginOrWhenConnected();
  testUpdatingText();
  testSetupWins();
  testSetupStartsOver();
  testConnectingAtStart();
  testNoWifiAfterThreeFailures();
  testRetryStartsCountingAgain();
  testShortDropIsHidden();
  testLongDropCountsFailuresDuringGrace();
  testTexts();
  testRemembersLastConnectedTime();
}
