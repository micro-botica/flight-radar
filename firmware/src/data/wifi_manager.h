#pragma once

#include <stdint.h>

#include <string>
#include <vector>

// A failed join, as reported by the Wi-Fi chip. Reason 0 means no failure.
struct WifiJoinFailure {
  int reason = 0;
  bool retrying = false;  // the Wi-Fi library already tries again by itself
};

// Hardware access used by WifiManager. The device uses ArduinoWifiDriver,
// the native tests use a fake, so the logic can run on a PC.
class WifiDriver {
 public:
  static constexpr int kScanRunning = -1;
  static constexpr int kScanFailed = -2;
  static constexpr int kAnyAccessPoint = -1;

  virtual ~WifiDriver() = default;
  virtual void init() = 0;  // station mode, no automatic reconnect
  virtual void disconnect() = 0;
  virtual void startScan() = 0;  // asynchronous
  virtual int scanComplete() = 0;  // count, kScanRunning or kScanFailed
  virtual std::string scanSsid(int index) = 0;
  virtual int scanRssi(int index) = 0;
  virtual int scanChannel(int index) = 0;
  virtual void scanDelete() = 0;
  // Start joining. scanIndex picks one access point from the scan results,
  // kAnyAccessPoint leaves the choice to the Wi-Fi chip.
  virtual void connect(const std::string& ssid, const std::string& password, int scanIndex) = 0;
  // The failure since connect() or the previous call, if there was one.
  virtual WifiJoinFailure takeJoinFailure() = 0;
  virtual std::string reasonName(int reason) = 0;
  virtual bool isAssociated() = 0;  // joined, maybe still without an IP address
  virtual bool isConnected() = 0;
  virtual int rssi() = 0;  // of the current connection
  virtual std::string localIp() = 0;
  virtual void log(const std::string& message) = 0;
};

class WifiClock {
 public:
  virtual ~WifiClock() = default;
  virtual uint32_t millis() = 0;
};

// A known Wi-Fi network, taken from a location profile.
struct WifiNetwork {
  std::string ssid;
  std::string password;
};

enum class WifiState {
  Idle,          // begin() not called yet
  Scanning,      // looking for known networks
  Connecting,    // join attempt in progress
  Connected,     // got an IP address
  Disconnected,  // lost the connection, waiting to retry
  NoNetwork      // scan found no known network, waiting to rescan
};

// Snapshot of the Wi-Fi status, meant to be read by the UI.
struct WifiStatus {
  WifiState state = WifiState::Idle;
  std::string ssid;          // network we are connected or connecting to
  int8_t rssi = 0;           // dBm, only valid when Connected
  uint32_t reconnects = 0;   // number of reconnect attempts since start
  uint32_t retryInMs = 0;    // Disconnected or NoNetwork: time until the next try
};

class WifiManager {
 public:
  static constexpr uint32_t kConnectTimeoutMs = 15000;
  static constexpr uint32_t kRejoinDelayMs = 1000;  // after a reported failure
  static constexpr uint32_t kMinRetryMs = 2000;
  static constexpr uint32_t kMaxRetryMs = 60000;

  WifiManager(WifiDriver& driver, WifiClock& clock)
      : driver_(driver), clock_(clock) {}

  // Replace the list of known networks (from the location profiles).
  void setNetworks(const std::vector<WifiNetwork>& networks);

  // Start Wi-Fi. If secrets.h defines WIFI_SSID and the network list is
  // empty, that network is used as a development fallback.
  void begin();

  // Call regularly from loop(). Non-blocking.
  void update();

  // Try again now instead of waiting for the backoff, for example when the
  // user taps "Opnieuw". Resets the backoff. Does nothing before begin().
  void retryNow();

  WifiStatus status() const;
  bool isConnected() const { return status_.state == WifiState::Connected; }

 private:
  void startScan();
  void handleScanResult();
  void startConnect(const WifiNetwork& network, int scanIndex);
  void join(int scanIndex);
  void handleJoinFailure(uint32_t now);
  void onConnected(uint32_t now);
  std::string describeReason(int reason);
  const WifiNetwork* strongestKnown(int count, int& scanIndex) const;

  WifiDriver& driver_;
  WifiClock& clock_;
  std::vector<WifiNetwork> networks_;
  WifiStatus status_;
  uint32_t stateSince_ = 0;
  uint32_t retryDelayMs_ = kMinRetryMs;

  // The current connect attempt. One attempt can hold several joins.
  WifiNetwork target_;
  int joins_ = 0;
  int lastReason_ = 0;
  bool rejoinPending_ = false;
  uint32_t failedAt_ = 0;
};
