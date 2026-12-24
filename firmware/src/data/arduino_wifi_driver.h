#pragma once

#ifdef ARDUINO

#include <Arduino.h>
#include <WiFi.h>
#include <esp_event.h>
#include <esp_wifi.h>

#include <atomic>

#include "wifi_manager.h"

// WifiDriver and WifiClock backed by the Arduino ESP32 core.
class ArduinoWifiDriver : public WifiDriver {
 public:
  void init() override {
    // The profiles hold the networks. Without this the Wi-Fi library keeps its
    // own copy in flash, and a flash write can make the picture jump (#226).
    // Only works before the first WiFi.mode().
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);  // WifiManager handles reconnecting
    // After WiFi.mode(), which creates the event loop. Once: init() runs
    // again after the setup portal.
    if (!listening_) {
      listening_ = esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                                              &ArduinoWifiDriver::onDisconnected, this) == ESP_OK;
      if (!listening_) Serial.println("WiFi: no disconnect reasons, registering failed");
    }
  }
  void disconnect() override { WiFi.disconnect(); }
  void startScan() override { WiFi.scanNetworks(true /* async */); }
  int scanComplete() override {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return kScanRunning;
    if (n == WIFI_SCAN_FAILED) return kScanFailed;
    return n;
  }
  std::string scanSsid(int index) override { return WiFi.SSID(index).c_str(); }
  int scanRssi(int index) override { return WiFi.RSSI(index); }
  int scanChannel(int index) override { return WiFi.channel(index); }
  void scanDelete() override { WiFi.scanDelete(); }
  // Without a BSSID the core does a fast scan: the chip joins the first
  // access point it finds with this name, not the strongest one.
  void connect(const std::string& ssid, const std::string& password, int scanIndex) override {
    const uint8_t* bssid = scanIndex >= 0 ? WiFi.BSSID(scanIndex) : nullptr;
    const int32_t channel = bssid ? WiFi.channel(scanIndex) : 0;
    failure_ = 0;
    WiFi.begin(ssid.c_str(), password.c_str(), channel, bssid);
  }
  WifiJoinFailure takeJoinFailure() override {
    const int value = failure_.exchange(0);
    return {value & 0xFFFF, (value & kCoreRetries) != 0};
  }
  std::string reasonName(int reason) override {
    // Names that the core does not know yet.
    if (reason == WIFI_REASON_ASSOC_COMEBACK_TIME_TOO_LONG) return "ASSOC_COMEBACK_TIME_TOO_LONG";
    if (reason == WIFI_REASON_SA_QUERY_TIMEOUT) return "SA_QUERY_TIMEOUT";
    const char* name = WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(reason));
    return name && name[0] ? name : "UNKNOWN";
  }
  bool isAssociated() override {
    return (WiFiGenericClass::getStatusBits() & STA_CONNECTED_BIT) != 0;
  }
  bool isConnected() override { return WiFi.status() == WL_CONNECTED; }
  int rssi() override { return WiFi.RSSI(); }
  std::string localIp() override { return WiFi.localIP().toString().c_str(); }
  void log(const std::string& message) override {
    Serial.println(message.c_str());
  }

 private:
  static constexpr int kCoreRetries = 1 << 16;

  // Runs in the system event task, so it only stores the reason.
  static void onDisconnected(void* arg, esp_event_base_t, int32_t, void* data) {
    auto* self = static_cast<ArduinoWifiDriver*>(arg);
    int reason = static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
    if (reason == 0) reason = WIFI_REASON_UNSPECIFIED;
    // Even with auto reconnect off, core 2.0.17 connects again by itself after
    // the first failure since boot (first_connect in WiFiGeneric.cpp).
    if (reason != WIFI_REASON_ASSOC_LEAVE && self->coreRetryLeft_) {
      self->coreRetryLeft_ = false;
      reason |= kCoreRetries;
    }
    self->failure_ = reason;
  }

  std::atomic<int> failure_{0};  // reason, plus kCoreRetries
  bool coreRetryLeft_ = true;    // only used in the event task
  bool listening_ = false;
};

class ArduinoWifiClock : public WifiClock {
 public:
  uint32_t millis() override { return ::millis(); }
};

#endif  // ARDUINO
