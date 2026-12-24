// Wi-Fi manager: connecting, backoff, roaming and fallback, with a fake driver and clock.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/data/wifi_manager.h"
#include "test_check.h"

struct FakeClock : WifiClock {
  uint32_t now = 0;
  uint32_t millis() override { return now; }
};

struct ScanEntry {
  std::string ssid;
  int rssi;
};

struct FakeDriver : WifiDriver {
  std::vector<ScanEntry> air;  // networks in range
  bool scanRunning = false;
  bool connected = false;
  bool autoJoin = true;  // joining a network in range succeeds at once
  int currentRssi = -50;
  int scansStarted = 0;
  std::string lastSsid, lastPassword;
  int joins = 0;
  int lastScanIndex = -99;
  WifiJoinFailure failure;  // what the chip reports next
  bool associated = false;
  bool scanDeleted = false;
  std::vector<std::string> logs;

  bool logged(const std::string& text) const {
    for (const auto& line : logs) {
      if (line.find(text) != std::string::npos) return true;
    }
    return false;
  }

  void init() override {}
  void disconnect() override { connected = false; }
  void startScan() override {
    scansStarted++;
    scanDeleted = false;
  }
  int scanComplete() override {
    return scanRunning ? kScanRunning : (int)air.size();
  }
  std::string scanSsid(int i) override { return air[i].ssid; }
  int scanRssi(int i) override { return air[i].rssi; }
  int scanChannel(int) override { return 6; }
  void scanDelete() override { scanDeleted = true; }
  WifiJoinFailure takeJoinFailure() override {
    WifiJoinFailure f = failure;
    failure = {};
    return f;
  }
  std::string reasonName(int reason) override { return "NAME" + std::to_string(reason); }
  bool isAssociated() override { return associated; }
  void connect(const std::string& ssid, const std::string& pw, int scanIndex) override {
    CHECK(scanIndex == kAnyAccessPoint || !scanDeleted);  // needs the results
    joins++;
    lastScanIndex = scanIndex;
    lastSsid = ssid;
    lastPassword = pw;
    if (autoJoin) connected = true;
  }
  bool isConnected() override { return connected; }
  int rssi() override { return currentRssi; }
  std::string localIp() override { return "192.168.1.50"; }
  void log(const std::string& message) override { logs.push_back(message); }
};

struct Fixture {
  FakeDriver driver;
  FakeClock clock;
  WifiManager wifi{driver, clock};
};

static void testConnectsToStrongestKnown() {
  puts("connects to the strongest known network");
  Fixture f;
  f.driver.air = {{"home", -70}, {"office", -40}, {"stranger", -20}};
  f.wifi.setNetworks({{"home", "hp"}, {"office", "op"}});
  f.wifi.begin();
  f.wifi.update();  // scan result -> connect
  CHECK(f.driver.lastSsid == "office");
  CHECK(f.driver.lastPassword == "op");
  f.wifi.update();  // connected
  WifiStatus s = f.wifi.status();
  CHECK(s.state == WifiState::Connected);
  CHECK(s.ssid == "office");
  CHECK(s.rssi == -50);
  CHECK(s.reconnects == 0);
  CHECK(f.wifi.isConnected());
}

static void testWaitsForScan() {
  puts("waits while the scan is running");
  Fixture f;
  f.driver.air = {{"home", -60}};
  f.driver.scanRunning = true;
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Scanning);
  f.driver.scanRunning = false;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Connecting);
}

static void testBackoffDoublesToMax() {
  puts("backoff goes from 2 s up to 60 s and resets after connecting");
  Fixture f;
  f.driver.air = {};  // router off
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::NoNetwork);

  const uint32_t expected[] = {2000, 4000, 8000, 16000, 32000, 60000, 60000};
  for (uint32_t delay : expected) {
    int before = f.driver.scansStarted;
    f.clock.now += delay - 1;
    f.wifi.update();
    CHECK(f.driver.scansStarted == before);  // not yet
    f.clock.now += 1;
    f.wifi.update();
    CHECK(f.driver.scansStarted == before + 1);  // retried after `delay`
    f.wifi.update();  // scan finds nothing again
    CHECK(f.wifi.status().state == WifiState::NoNetwork);
  }
  CHECK(f.wifi.status().reconnects == 7);

  // Router comes back: connect and reset the backoff.
  f.driver.air = {{"home", -55}};
  f.clock.now += 60000;
  f.wifi.update();  // rescan starts
  f.wifi.update();  // connect
  f.wifi.update();  // connected
  CHECK(f.wifi.status().state == WifiState::Connected);

  // Lose it again: first retry is back at 2 s.
  f.driver.connected = false;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Disconnected);
  int before = f.driver.scansStarted;
  f.clock.now += 2000;
  f.wifi.update();
  CHECK(f.driver.scansStarted == before + 1);
}

static void testReconnectsAfterRouterCycle() {
  puts("reconnects after the router is switched off and on");
  Fixture f;
  f.driver.air = {{"home", -55}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  f.wifi.update();
  CHECK(f.wifi.isConnected());

  f.driver.air = {};
  f.driver.connected = false;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Disconnected);
  f.clock.now += 2000;
  f.wifi.update();  // rescan
  f.wifi.update();  // nothing found
  CHECK(f.wifi.status().state == WifiState::NoNetwork);

  f.driver.air = {{"home", -55}};
  f.clock.now += 4000;
  f.wifi.update();  // rescan
  f.wifi.update();  // connect
  f.wifi.update();  // connected
  CHECK(f.wifi.isConnected());
  CHECK(f.wifi.status().reconnects == 2);
}

static void testConnectTimeout() {
  puts("a join attempt that never succeeds times out");
  Fixture f;
  f.driver.autoJoin = false;
  f.driver.air = {{"home", -55}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Connecting);
  f.clock.now += WifiManager::kConnectTimeoutMs;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Connecting);  // not yet (> only)
  f.clock.now += 1;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Disconnected);
}

static void testRoamsToStrongerAfterRescan() {
  puts("picks up a stronger known network after a rescan");
  Fixture f;
  f.driver.air = {{"home", -80}};
  f.wifi.setNetworks({{"home", "hp"}, {"office", "op"}});
  f.wifi.begin();
  f.wifi.update();
  f.wifi.update();
  CHECK(f.wifi.status().ssid == "home");

  // Drop the link; at the rescan "office" is now stronger.
  f.driver.air = {{"home", -80}, {"office", -45}};
  f.driver.connected = false;
  f.wifi.update();
  f.clock.now += 2000;
  f.wifi.update();  // rescan
  f.wifi.update();  // connect
  f.wifi.update();  // connected
  CHECK(f.wifi.status().ssid == "office");
  CHECK(f.wifi.isConnected());
}

static void testFallbackToSecrets() {
  puts("falls back to WIFI_SSID and WIFI_PASSWORD when no networks are set");
  Fixture f;
  f.driver.air = {{"fallback-ssid", -60}};
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.driver.lastSsid == "fallback-ssid");
  CHECK(f.driver.lastPassword == "fallback-pass");
}

static void testConfiguredNetworksBeatFallback() {
  puts("configured networks take precedence over the fallback");
  Fixture f;
  f.driver.air = {{"fallback-ssid", -30}, {"home", -70}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.driver.lastSsid == "home");
}

static void testStatusBeforeBeginAndRssi() {
  puts("status() before begin and RSSI updates while connected");
  Fixture f;
  WifiStatus s = f.wifi.status();
  CHECK(s.state == WifiState::Idle);
  CHECK(s.ssid.empty());
  CHECK(s.reconnects == 0);

  f.driver.air = {{"home", -55}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  CHECK(f.wifi.status().state == WifiState::Scanning);
  f.wifi.update();
  f.wifi.update();
  f.driver.currentRssi = -63;
  f.wifi.update();
  CHECK(f.wifi.status().rssi == -63);
}

static void testRetryNowAndCountdown() {
  puts("retryNow() rescans at once and the countdown shows the wait");
  Fixture f;
  f.wifi.retryNow();  // before begin(): nothing happens
  CHECK(f.wifi.status().state == WifiState::Idle);
  CHECK(f.driver.scansStarted == 0);

  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();  // nothing in range
  CHECK(f.wifi.status().state == WifiState::NoNetwork);
  CHECK(f.wifi.status().retryInMs == WifiManager::kMinRetryMs);
  f.clock.now += 500;
  CHECK(f.wifi.status().retryInMs == WifiManager::kMinRetryMs - 500);
  f.clock.now += 1500;
  f.wifi.update();  // rescan after 2 s, backoff doubles to 4 s
  f.wifi.update();
  CHECK(f.wifi.status().retryInMs == 4000);

  const int before = f.driver.scansStarted;
  f.driver.air = {{"home", -55}};
  f.wifi.retryNow();
  CHECK(f.driver.scansStarted == before + 1);
  CHECK(f.wifi.status().state == WifiState::Scanning);
  CHECK(f.wifi.status().retryInMs == 0);
  f.wifi.update();
  f.wifi.update();
  CHECK(f.wifi.isConnected());

  // The backoff starts again at the minimum after retryNow().
  f.driver.air = {};
  f.driver.connected = false;
  f.wifi.update();
  CHECK(f.wifi.status().retryInMs == WifiManager::kMinRetryMs);
}

// A fixture that is joining "home", with a join that does not succeed.
struct JoiningFixture : Fixture {
  JoiningFixture() {
    driver.autoJoin = false;
    driver.air = {{"home", -80}, {"stranger", -30}, {"home", -55}};
    wifi.setNetworks({{"home", "hp"}});
    wifi.begin();
    wifi.update();
  }
  void fail(int reason, bool retrying = false) {
    driver.failure = {reason, retrying};
    wifi.update();
  }
  void wait(uint32_t ms) {
    clock.now += ms;
    wifi.update();
  }
};

static void testJoinsStrongestAccessPoint() {
  puts("joins the strongest access point of a network with several");
  JoiningFixture f;
  CHECK(f.driver.joins == 1);
  CHECK(f.driver.lastScanIndex == 2);
  CHECK(f.driver.scanDeleted);
  CHECK(f.driver.logged("2 of this network in range"));
}

static void testRejoinsAfterReportedFailure() {
  puts("a reported failure starts a new join after 1 s, not after the timeout");
  JoiningFixture f;
  f.clock.now += 300;
  f.fail(2);
  CHECK(f.driver.logged("WiFi: join 1 failed after 300 ms, reason 2 (NAME2)"));
  CHECK(f.wifi.status().state == WifiState::Connecting);
  f.wait(WifiManager::kRejoinDelayMs - 1);
  CHECK(f.driver.joins == 1);
  f.driver.autoJoin = true;
  f.wait(1);
  CHECK(f.driver.joins == 2);
  CHECK(f.driver.lastScanIndex == WifiDriver::kAnyAccessPoint);
  CHECK(f.driver.lastSsid == "home");
  CHECK(f.driver.lastPassword == "hp");
  f.wifi.update();
  CHECK(f.wifi.isConnected());
  CHECK(f.wifi.status().reconnects == 0);  // still the first attempt
}

static void testRejoinsStayWithinTheAttempt() {
  puts("repeated failures keep the attempt at 15 s");
  JoiningFixture f;
  for (int i = 0; i < 15; i++) {
    f.fail(2);
    CHECK(f.wifi.status().state == WifiState::Connecting);
    f.wait(WifiManager::kRejoinDelayMs);
  }
  CHECK(f.driver.joins == 16);
  f.wait(1);
  CHECK(f.wifi.status().state == WifiState::Disconnected);
  CHECK(f.driver.logged("connect timed out, joins 16, last reason 2 (NAME2), not joined"));
  CHECK(f.driver.scansStarted == 1);
}

static void testLeavesLibraryRetryAlone() {
  puts("does not disturb the join that the Wi-Fi library starts itself");
  JoiningFixture f;
  f.fail(2, true);
  f.wait(5000);
  CHECK(f.driver.joins == 1);
  f.fail(2);  // that one failed as well: now it is up to us
  CHECK(f.driver.logged("join 2 failed"));
  f.wait(WifiManager::kRejoinDelayMs);
  CHECK(f.driver.joins == 2);
}

static void testWrongPasswordEndsEarly() {
  puts("a wrong password gets two joins per attempt, then the backoff");
  for (int reason : {15, 202, 204}) {
    JoiningFixture f;
    f.fail(reason);
    f.wait(WifiManager::kRejoinDelayMs);
    CHECK(f.driver.joins == 2);
    CHECK(f.wifi.status().state == WifiState::Connecting);
    f.fail(reason);
    CHECK(f.wifi.status().state == WifiState::Disconnected);
    CHECK(f.wifi.status().retryInMs == WifiManager::kMinRetryMs);
    f.wait(WifiManager::kMinRetryMs - 1);
    CHECK(f.driver.joins == 2);
    CHECK(f.driver.scansStarted == 1);
    f.wait(1);
    CHECK(f.driver.scansStarted == 2);
  }
}

static void testOwnDisconnectDoesNotRejoin() {
  puts("reason 8 is logged but does not start a new join");
  JoiningFixture f;
  f.fail(8);
  f.wait(5000);
  CHECK(f.driver.logged("reason 8"));
  CHECK(f.driver.joins == 1);
  CHECK(f.wifi.status().state == WifiState::Connecting);
}

static void testTimeoutWithoutAddress() {
  puts("a timeout without a reason tells whether the board had joined");
  JoiningFixture f;
  f.driver.associated = true;
  f.wait(WifiManager::kConnectTimeoutMs + 1);
  CHECK(f.driver.logged("joins 1, last reason none, joined but no IP address"));
}

static void testKeepsLateConnection() {
  puts("a join that finishes just after the timeout is kept");
  JoiningFixture f;
  f.wait(WifiManager::kConnectTimeoutMs + 1);
  CHECK(f.wifi.status().state == WifiState::Disconnected);
  f.driver.connected = true;
  f.wait(WifiManager::kMinRetryMs);
  CHECK(f.wifi.isConnected());
  CHECK(f.driver.connected);
  CHECK(f.driver.scansStarted == 1);
}

static void testLogsWhyConnectionWasLost() {
  puts("a lost connection is logged with its reason");
  Fixture f;
  f.driver.air = {{"home", -55}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  f.wifi.update();
  CHECK(f.wifi.isConnected());
  f.driver.connected = false;
  f.driver.failure = {200, true};
  f.wifi.update();
  CHECK(f.driver.logged("WiFi: connection lost, reason 200 (NAME200)"));
}

void runWifiTests() {
  testJoinsStrongestAccessPoint();
  testRejoinsAfterReportedFailure();
  testRejoinsStayWithinTheAttempt();
  testLeavesLibraryRetryAlone();
  testWrongPasswordEndsEarly();
  testOwnDisconnectDoesNotRejoin();
  testTimeoutWithoutAddress();
  testKeepsLateConnection();
  testLogsWhyConnectionWasLost();
  testConnectsToStrongestKnown();
  testWaitsForScan();
  testBackoffDoublesToMax();
  testReconnectsAfterRouterCycle();
  testConnectTimeout();
  testRoamsToStrongerAfterRescan();
  testFallbackToSecrets();
  testConfiguredNetworksBeatFallback();
  testStatusBeforeBeginAndRssi();
  testRetryNowAndCountdown();
}
