#pragma once

// Pure rules for the status screens (setup, connecting to Wi-Fi, no Wi-Fi, a
// firmware update),
// free of LVGL so they can be tested on a PC. StatusTracker decides which
// status screen to show from the Wi-Fi state; the texts on the screens are
// built by the functions in statuslogic.

#include <stdint.h>
#include <stdio.h>

#include <string>

#include "../data/wifi_manager.h"

// StatusTracker never chooses Updating: the firmware update (#25) shows it.
enum class StatusKind { None, Setup, Connecting, NoWifi, Updating };

struct StatusInput {
  bool setupActive = false;  // The setup portal (QR code) is running
  WifiStatus wifi;
  int minuteOfDay = -1;  // Local time in minutes since midnight, -1 when unknown
};

// What the status layer should show.
struct StatusView {
  StatusKind kind = StatusKind::None;
  std::string ssid;              // Network name to show, empty when not known yet
  int attempt = 1;               // Connecting: attempt number, 1 to kMaxAttempts
  bool retrying = false;         // NoWifi: a new attempt is running right now
  uint32_t retryInMs = 0;        // NoWifi: time until the next attempt
  int lastConnectedMinute = -1;  // Minute of day of the last connection, -1 if none
  int percent = 0;               // Updating: how much of the new version is in
};

class StatusTracker {
 public:
  // A lost connection that comes back within this time shows no status
  // screen, so a short drop does not flash over the radar.
  static constexpr uint32_t kLostGraceMs = 10000;
  // Failed attempts before "Verbinden" turns into "Geen wifi".
  static constexpr int kMaxAttempts = 3;

  StatusView update(const StatusInput& in, uint32_t nowMs) {
    const WifiState s = in.wifi.state;
    if (!in.wifi.ssid.empty()) ssid_ = in.wifi.ssid;

    const bool trying = prev_ == WifiState::Scanning || prev_ == WifiState::Connecting;
    const bool waiting = s == WifiState::Disconnected || s == WifiState::NoNetwork;
    if (trying && waiting) failures_++;

    if (s == WifiState::Connected) {
      failures_ = 0;
      inGrace_ = false;
      if (in.minuteOfDay >= 0) lastConnectedMinute_ = in.minuteOfDay;
    } else if (prev_ == WifiState::Connected) {
      inGrace_ = true;
      lostAtMs_ = nowMs;
    }
    prev_ = s;

    StatusView view;
    view.ssid = ssid_;
    view.lastConnectedMinute = lastConnectedMinute_;
    if (in.setupActive) {
      // The setup may choose another network: afterwards it starts over with
      // "Verbinden met wifi", not with "Geen wifi" about the old network.
      retry();
      ssid_.clear();
      view.kind = StatusKind::Setup;
      return view;
    }
    if (s == WifiState::Idle || s == WifiState::Connected) return view;
    if (inGrace_) {
      if (nowMs - lostAtMs_ < kLostGraceMs) return view;
      inGrace_ = false;
    }
    if (failures_ >= kMaxAttempts) {
      view.kind = StatusKind::NoWifi;
      view.retrying = !waiting;
      view.retryInMs = waiting ? in.wifi.retryInMs : 0;
    } else {
      view.kind = StatusKind::Connecting;
      view.attempt = failures_ + 1;
    }
    return view;
  }

  // The user tapped "Opnieuw": start counting attempts again.
  void retry() {
    failures_ = 0;
    inGrace_ = false;
  }

 private:
  WifiState prev_ = WifiState::Idle;
  int failures_ = 0;
  bool inGrace_ = false;
  uint32_t lostAtMs_ = 0;
  std::string ssid_;
  int lastConnectedMinute_ = -1;
};

namespace statuslogic {

// Second line on "Verbinden met wifi": the network, or that it is searching.
inline std::string connectingNetwork(const StatusView& v) {
  return v.ssid.empty() ? "Zoeken naar je netwerk" : v.ssid;
}

inline std::string attemptText(const StatusView& v) {
  char buf[32];
  snprintf(buf, sizeof(buf), "Poging %d van %d", v.attempt, StatusTracker::kMaxAttempts);
  return buf;
}

inline std::string percentText(const StatusView& v) { return std::to_string(v.percent) + "%"; }

// Explanation on "Geen wifi", two short lines.
inline std::string noWifiText(const StatusView& v) {
  std::string first = v.ssid.empty() ? "Geen bekend netwerk gevonden."
                                     : v.ssid + " is niet bereikbaar.";
  if (v.retrying) return first + "\nBezig met een nieuwe poging.";
  const uint32_t seconds = (v.retryInMs + 999) / 1000;
  char buf[48];
  if (seconds >= 60) {
    snprintf(buf, sizeof(buf), "Nieuwe poging over 1 minuut.");
  } else if (seconds <= 1) {
    snprintf(buf, sizeof(buf), "Nieuwe poging over 1 seconde.");
  } else {
    snprintf(buf, sizeof(buf), "Nieuwe poging over %u seconden.", static_cast<unsigned>(seconds));
  }
  return first + "\n" + buf;
}

// "Laatst verbonden om 14:12", or empty when it was never connected.
inline std::string lastConnectedText(const StatusView& v) {
  if (v.lastConnectedMinute < 0) return "";
  char buf[40];
  snprintf(buf, sizeof(buf), "Laatst verbonden om %02d:%02d", v.lastConnectedMinute / 60 % 24,
           v.lastConnectedMinute % 60);
  return buf;
}

}  // namespace statuslogic
