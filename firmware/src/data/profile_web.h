#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include <functional>

#include "data/profile_store.h"
#include "data/web_pin.h"

// Escapes text for HTML, and builds a full page in the style of this web
// page. Shared with the firmware update page (ota_web.cpp).
String webEscape(const String& in);
String webPage(const String& title, const String& body);

// Web page on the device to manage the location profiles from a phone.
// Reachable on the local network at http://flightradar.local (or the IP
// address). Starts once Wi-Fi is connected.
//
// Every page asks for the PIN of the board first (issue #200, see WebPin).
// The stored Wi-Fi passwords are never sent back to the browser.
class ProfileWeb {
 public:
  static constexpr const char* kHostname = "flightradar";

  ProfileWeb(ProfileStore& store, WebPin& pin) : store_(store), pin_(pin) {}

  // Called after the profiles were changed through the web page, so the Wi-Fi
  // manager can pick up the new list of networks.
  void onProfilesChanged(std::function<void()> callback) { changed_ = callback; }

  // Call regularly from loop(). Starts the server when Wi-Fi comes up and
  // stops it when Wi-Fi is lost.
  void update(bool wifiConnected);

  // The server, so other pages (firmware update) can add their routes. Those
  // check the login themselves, see webPinAuthorized().
  WebServer& server() { return server_; }

 private:
  void start();
  void stop();
  // Runs the handler when the browser entered the PIN, otherwise sends it to
  // the PIN page.
  void guarded(void (ProfileWeb::*handler)());
  void handleLogin();
  void handleLoginPost();
  void handleLogout();
  void handlePin();
  void handlePinPost();
  void handleList();
  void handleEdit();
  void handleSave();
  void handleActivate();
  void handleDeleteConfirm();
  void handleDelete();
  void sendPage(const String& title, const String& body, int status = 200);
  void redirectHome(const String& message = String());
  bool indexArg(const char* name, size_t& index);

  ProfileStore& store_;
  WebPin& pin_;
  WebServer server_{80};
  std::function<void()> changed_;
  bool running_ = false;
};
