#pragma once

#ifdef ARDUINO

#include <functional>
#include <string>

#include "portal_core.h"

// Access point "Radar-XXXX" with a WPA2 password and a captive portal. Call begin(), then
// update() from loop(). When the user has filled in the form, the callback
// gets the validated result.
class SetupPortal {
 public:
  using DoneCallback = std::function<void(const SetupResult&)>;

  void begin(DoneCallback onDone);
  void update();
  bool active() const { return active_; }
  const std::string& apName() const { return apName_; }
  // Random password of the access point, new on every begin(). Only for the
  // setup screen: never log it.
  const std::string& password() const { return password_; }
  // Address of the setup page without "http://", e.g. "4.3.2.1".
  const std::string& address() const { return address_; }

 private:
  void handleRoot();
  void handleSave();
  void handleRedirect();
  void updateScan();
  void sendPage(int code, const std::string& html);

  bool active_ = false;
  std::string apName_;
  std::string password_;
  std::string address_;
  std::string url_;
  DoneCallback onDone_;
};

#endif  // ARDUINO
