#include "wifi_manager.h"

// The native tests pass their own WIFI_SSID and WIFI_PASSWORD as build
// flags; a local secrets.h must not override those.
#if !defined(WIFI_SSID) && __has_include("secrets.h")
#include "secrets.h"
#endif

namespace {

// Reason codes of the Wi-Fi chip (wifi_err_reason_t) that need their own
// handling. The numbers are repeated here because the tests run on a PC.
constexpr int kReasonAssocLeave = 8;         // the link was ended on purpose
constexpr int kReason4WayTimeout = 15;       // these three fit a wrong password
constexpr int kReasonAuthFail = 202;
constexpr int kReasonHandshakeTimeout = 204;

bool looksLikeWrongPassword(int reason) {
  return reason == kReason4WayTimeout || reason == kReasonAuthFail ||
         reason == kReasonHandshakeTimeout;
}

}  // namespace

void WifiManager::setNetworks(const std::vector<WifiNetwork>& networks) {
  networks_ = networks;
}

void WifiManager::begin() {
#if defined(WIFI_SSID)
  // Development fallback: use secrets.h when no profiles are configured.
  if (networks_.empty()) {
    networks_.push_back({WIFI_SSID, WIFI_PASSWORD});
  }
#endif
  driver_.init();
  startScan();
}

void WifiManager::startScan() {
  driver_.disconnect();
  driver_.scanDelete();
  driver_.startScan();
  status_.state = WifiState::Scanning;
  status_.ssid = "";
  stateSince_ = clock_.millis();
}

// Pick the known network with the strongest signal from the scan results.
// scanIndex becomes the access point that signal belongs to.
const WifiNetwork* WifiManager::strongestKnown(int count, int& scanIndex) const {
  const WifiNetwork* best = nullptr;
  int bestRssi = -1000;
  for (int i = 0; i < count; i++) {
    std::string ssid = driver_.scanSsid(i);
    int rssi = driver_.scanRssi(i);
    for (const auto& known : networks_) {
      if (ssid == known.ssid && rssi > bestRssi) {
        bestRssi = rssi;
        best = &known;
        scanIndex = i;
      }
    }
  }
  return best;
}

void WifiManager::handleScanResult() {
  int count = driver_.scanComplete();
  if (count == WifiDriver::kScanRunning) return;

  int scanIndex = WifiDriver::kAnyAccessPoint;
  const WifiNetwork* best = count > 0 ? strongestKnown(count, scanIndex) : nullptr;

  if (best) {
    int accessPoints = 0;
    for (int i = 0; i < count; i++) {
      if (driver_.scanSsid(i) == best->ssid) accessPoints++;
    }
    driver_.log("WiFi: strongest access point on channel " +
                std::to_string(driver_.scanChannel(scanIndex)) + ", " +
                std::to_string(driver_.scanRssi(scanIndex)) + " dBm, " +
                std::to_string(accessPoints) + " of this network in range");
    startConnect(*best, scanIndex);  // needs the scan results
    driver_.scanDelete();
  } else {
    driver_.scanDelete();
    driver_.log("WiFi: no known network found");
    status_.state = WifiState::NoNetwork;
    stateSince_ = clock_.millis();
  }
}

void WifiManager::startConnect(const WifiNetwork& network, int scanIndex) {
  driver_.log("WiFi: connecting to " + network.ssid);
  target_ = network;
  joins_ = 0;
  lastReason_ = 0;
  join(scanIndex);
  status_.state = WifiState::Connecting;
  status_.ssid = network.ssid;
  stateSince_ = clock_.millis();
}

void WifiManager::join(int scanIndex) {
  joins_++;
  rejoinPending_ = false;
  driver_.connect(target_.ssid, target_.password, scanIndex);
}

std::string WifiManager::describeReason(int reason) {
  return "reason " + std::to_string(reason) + " (" + driver_.reasonName(reason) + ")";
}

// The chip tries to join only once and then stays silent. So act on the
// failure it reports instead of waiting for the timeout.
void WifiManager::handleJoinFailure(uint32_t now) {
  const WifiJoinFailure failure = driver_.takeJoinFailure();
  if (failure.reason == 0) return;
  lastReason_ = failure.reason;
  driver_.log("WiFi: join " + std::to_string(joins_) + " failed after " +
              std::to_string(now - stateSince_) + " ms, " + describeReason(failure.reason));

  if (failure.retrying) {
    joins_++;  // the library has started the next join, do not disturb it
  } else if (failure.reason == kReasonAssocLeave) {
    // Also reported for our own disconnect: only the timeout ends this.
  } else if (looksLikeWrongPassword(failure.reason) && joins_ >= 2) {
    // More tries in a row do not help and can make a router block the board.
    status_.state = WifiState::Disconnected;
    stateSince_ = now;
  } else {
    rejoinPending_ = true;
    failedAt_ = now;
  }
}

void WifiManager::onConnected(uint32_t now) {
  driver_.log("WiFi: connected, IP " + driver_.localIp());
  if (status_.state == WifiState::Connecting) {
    driver_.log("WiFi: join " + std::to_string(joins_) + " succeeded after " +
                std::to_string(now - stateSince_) + " ms");
  }
  status_.state = WifiState::Connected;
  status_.rssi = driver_.rssi();
  retryDelayMs_ = kMinRetryMs;
}

void WifiManager::update() {
  uint32_t now = clock_.millis();
  switch (status_.state) {
    case WifiState::Idle:
      break;

    case WifiState::Scanning:
      handleScanResult();
      break;

    case WifiState::Connecting:
      if (driver_.isConnected()) {
        onConnected(now);
        break;
      }
      handleJoinFailure(now);
      if (status_.state != WifiState::Connecting) break;
      if (now - stateSince_ > kConnectTimeoutMs) {
        driver_.log("WiFi: connect timed out, joins " + std::to_string(joins_) + ", last " +
                    (lastReason_ ? describeReason(lastReason_) : "reason none") +
                    (driver_.isAssociated() ? ", joined but no IP address" : ", not joined"));
        status_.state = WifiState::Disconnected;
        stateSince_ = now;
      } else if (rejoinPending_ && now - failedAt_ >= kRejoinDelayMs) {
        // Any access point: the strongest one may be the one that refuses.
        join(WifiDriver::kAnyAccessPoint);
      }
      break;

    case WifiState::Connected:
      if (!driver_.isConnected()) {
        const WifiJoinFailure failure = driver_.takeJoinFailure();
        driver_.log("WiFi: connection lost" +
                    (failure.reason ? ", " + describeReason(failure.reason) : std::string()));
        status_.state = WifiState::Disconnected;
        stateSince_ = now;
      } else {
        status_.rssi = driver_.rssi();
      }
      break;

    case WifiState::Disconnected:
      // A join that finishes late, or a reconnect by the Wi-Fi library: keep
      // it. A new scan would break the working connection.
      if (driver_.isConnected()) {
        onConnected(now);
        break;
      }
      [[fallthrough]];
    case WifiState::NoNetwork:
      // Retry with exponential backoff. Rescanning also covers the case
      // where a stronger or different known network is now in range.
      if (now - stateSince_ >= retryDelayMs_) {
        retryDelayMs_ = retryDelayMs_ * 2 > kMaxRetryMs ? kMaxRetryMs : retryDelayMs_ * 2;
        status_.reconnects++;
        startScan();
      }
      break;
  }
}

void WifiManager::retryNow() {
  if (status_.state == WifiState::Idle) return;
  driver_.log("WiFi: retry requested");
  retryDelayMs_ = kMinRetryMs;
  startScan();
}

WifiStatus WifiManager::status() const {
  WifiStatus s = status_;
  if (s.state == WifiState::Disconnected || s.state == WifiState::NoNetwork) {
    const uint32_t waited = clock_.millis() - stateSince_;
    s.retryInMs = waited >= retryDelayMs_ ? 0 : retryDelayMs_ - waited;
  }
  return s;
}
