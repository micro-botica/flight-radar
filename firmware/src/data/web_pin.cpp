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

WebPin::Login WebPin::login(WebServer& server, const String& typed) {
  const uint32_t now = millis();
  if (limiter_.locked(now)) return Login::Locked;
  std::string candidate = typed.c_str();
  // Allow "482 913" as it is shown on the screen.
  std::string digits;
  for (char c : candidate) {
    if (c != ' ') digits += c;
  }
  if (!webpin::isValidPin(digits)) return Login::Invalid;
  if (!webpin::constantTimeEquals(digits, pin_)) {
    if (limiter_.fail(now)) Serial.println("Web PIN: too many wrong PINs, waiting 60 s");
    return limiter_.locked(now) ? Login::Locked : Login::Wrong;
  }
  limiter_.succeed();
  const std::string token = webpin::makeToken(hardwareRandom);
  sessions_.add(token, now);
  String cookie = String(webpin::kCookieName) + "=" + token.c_str() +
                  "; Max-Age=" + String((unsigned long)webpin::kSessionSeconds) +
                  "; Path=/; HttpOnly; SameSite=Strict";
  server.sendHeader("Set-Cookie", cookie);
  Serial.println("Web PIN: browser logged in");
  return Login::Ok;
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
