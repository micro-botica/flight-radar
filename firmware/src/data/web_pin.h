#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include <string>

#include "data/web_pin_core.h"

// The PIN that protects the web pages of the board (issue #200): the profile
// page and, once it is merged, the firmware update page (#180).
//
// - The PIN has six digits. It is made once with esp_random() and kept in NVS
//   in its own namespace, so it survives restarts and profile changes. It is
//   never written to the serial log; the clock screen shows it on a long
//   press.
// - A browser that entered the right PIN gets a session cookie (HttpOnly,
//   random token). The tokens live in RAM: a login lasts 30 days or until the
//   board restarts, whichever comes first. Up to four browsers at once.
// - After five wrong PINs in a row nobody can try for 60 seconds.
class WebPin {
 public:
  // Loads the PIN from NVS, or makes and stores a new one. Call once in
  // setup(), before the web server starts.
  void begin();

  // The six digits, for the screen. Empty before begin().
  const char* pin() const { return pin_.c_str(); }

  // Call regularly from loop(): drops expired logins.
  void update();

  // Asks the server to keep the Cookie header of each request. Call before
  // or right after server.begin().
  static void collectHeaders(WebServer& server);

  // True when the current request carries the cookie of a valid login.
  bool authorized(WebServer& server) const;

  // Result of a PIN typed in the login form.
  enum class Login { Ok, Wrong, Locked, Invalid };
  // Checks the PIN. On Ok it adds the Set-Cookie header to the response, so
  // send the response (a redirect) right after.
  Login login(WebServer& server, const String& pin);
  // Ends the login of the current request and clears its cookie.
  void logout(WebServer& server);

  // Seconds to wait after too many wrong PINs, 0 when trying is allowed.
  uint32_t secondsLeft() const { return limiter_.secondsLeft(millis()); }

 private:
  bool tokenFromRequest(WebServer& server, std::string& token) const;

  std::string pin_;
  webpin::AttemptLimiter limiter_;
  webpin::SessionTable sessions_;
};

// For other pages on the same server, such as the firmware update (#180):
// true when the current request comes from a browser that entered the PIN.
// False (refuse) before WebPin::begin() ran.
bool webPinAuthorized(WebServer& server);
