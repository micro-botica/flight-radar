#include "web_pin.h"

#include <Preferences.h>
#include <bootloader_random.h>
#include <esp_random.h>

namespace {

// Own NVS namespace: ProfileStore::save() clears the "profiles" namespace.
constexpr const char* kNamespace = "webpin";
constexpr const char* kPinKey = "pin";

const WebPin* instance = nullptr;

uint32_t hardwareRandom() { return esp_random(); }

void logLocked() { Serial.println("Web PIN: too many wrong PINs, waiting 60 s"); }

}  // namespace

void WebPin::begin() {
  Preferences prefs;
  prefs.begin(kNamespace, false);
  String stored = prefs.getString(kPinKey, "");
  pin_ = stored.c_str();
  if (!webpin::isValidPin(pin_)) {
    // esp_random() is only truly random while the radio or this entropy
    // source is on. Wi-Fi has not started yet, so switch the source on for
    // the moment the PIN is made (once per board).
    bootloader_random_enable();
    pin_ = webpin::makePin(hardwareRandom);
    bootloader_random_disable();
    prefs.putString(kPinKey, pin_.c_str());
    Serial.println("Web PIN: new PIN created, hold the clock to see it");
  }
  prefs.end();
  instance = this;
}

void WebPin::update() { sessions_.expire(millis()); }

void WebPin::collectHeaders(WebServer& server) {
  static const char* keys[] = {"Cookie"};
  server.collectHeaders(keys, 1);
}

bool WebPin::tokenFromRequest(WebServer& server, std::string& token) const {
  if (!server.hasHeader("Cookie")) return false;
  const String header = server.header("Cookie");
  return webpin::cookieValue(header.c_str(), webpin::kCookieName, token);
}

bool WebPin::authorized(WebServer& server) const {
  std::string token;
  if (!tokenFromRequest(server, token)) return false;
  return sessions_.valid(token, millis());
}

void WebPin::startSession(WebServer& server) {
  const std::string token = webpin::makeToken(hardwareRandom);
  sessions_.add(token, millis());
  String cookie = String(webpin::kCookieName) + "=" + token.c_str() +
                  "; Max-Age=" + String((unsigned long)webpin::kSessionSeconds) +
                  "; Path=/; HttpOnly; SameSite=Strict";
  server.sendHeader("Set-Cookie", cookie);
}

WebPin::Login WebPin::login(WebServer& server, const String& typed) {
  const uint32_t now = millis();
  const bool wasLocked = limiter_.locked(now);
  const Login result = webpin::checkPin(limiter_, pin_, typed.c_str(), now);
  if (result == Login::Locked && !wasLocked) logLocked();
  if (result == Login::Ok) {
    startSession(server);
    Serial.println("Web PIN: browser logged in");
  }
  return result;
}

webpin::PinChange WebPin::change(WebServer& server, const String& current, const String& wanted,
                                 const String& repeated) {
  const uint32_t now = millis();
  const bool wasLocked = limiter_.locked(now);
  std::string newPin;
  const webpin::PinChange result = webpin::checkPinChange(
      limiter_, pin_, current.c_str(), wanted.c_str(), repeated.c_str(), now, newPin);
  if (result == webpin::PinChange::Locked && !wasLocked) logLocked();
  if (result != webpin::PinChange::Ok) return result;

  // Flash first: when that fails the old PIN stays, also after a restart.
  Preferences prefs;
  const bool stored = prefs.begin(kNamespace, false) &&
                      prefs.putString(kPinKey, newPin.c_str()) == webpin::kPinLength;
  prefs.end();
  if (!stored) {
    Serial.println("Web PIN: could not store the new PIN");
    return webpin::PinChange::NotStored;
  }
  pin_ = newPin;
  // A new token for this browser too, so a copy of its old cookie is useless.
  sessions_.clear();
  startSession(server);
  Serial.println("Web PIN: PIN changed, other browsers logged out");
  return result;
}

void WebPin::logout(WebServer& server) {
  std::string token;
  if (tokenFromRequest(server, token)) sessions_.remove(token);
  server.sendHeader("Set-Cookie", String(webpin::kCookieName) +
                                      "=; Max-Age=0; Path=/; HttpOnly; SameSite=Strict");
}

bool webPinAuthorized(WebServer& server) {
  return instance != nullptr && instance->authorized(server);
}
