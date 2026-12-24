#include "profile_web.h"

#include <ESPmDNS.h>

#include "data/geocoder.h"
#include "data/postcode.h"
#include "data/profile_core.h"

String webEscape(const String& in) {
  String out;
  out.reserve(in.length() + 8);
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

namespace {

String esc(const String& in) { return webEscape(in); }

// Normalised to "1234 AB". False when it is not a Dutch postcode.
bool normalisePostcode(const String& in, String& out) {
  out = postcode::normalize(in.c_str()).c_str();
  return out.length() > 0;
}

const char kStyle[] =
    "<style>"
    "body{font-family:system-ui,sans-serif;background:#0b0f14;color:#e8edf2;"
    "margin:0;padding:16px;max-width:480px;margin:auto}"
    "h1{font-size:22px}"
    ".card{background:#161c24;border-radius:12px;padding:14px;margin:10px 0}"
    ".card.active{border:2px solid #4ade80}"
    ".sub{color:#9aa7b4;font-size:14px}"
    ".badge{background:#4ade80;color:#0b0f14;border-radius:8px;padding:2px 8px;"
    "font-size:12px;font-weight:600;margin-left:6px}"
    "label{display:block;margin:12px 0 4px;font-size:14px}"
    "input,select{width:100%;box-sizing:border-box;padding:12px;font-size:16px;"
    "border-radius:8px;border:1px solid #2b3642;background:#0b0f14;color:#e8edf2}"
    "button,.btn{display:inline-block;padding:12px 16px;margin:8px 8px 0 0;"
    "font-size:16px;border-radius:8px;border:0;background:#2b3642;color:#e8edf2;"
    "text-decoration:none;cursor:pointer}"
    ".primary{background:#4ade80;color:#0b0f14;font-weight:600}"
    ".danger{background:#f87171;color:#0b0f14;font-weight:600}"
    ".msg{background:#1e3a2a;border-radius:8px;padding:10px;margin:10px 0}"
    ".err{background:#472222}"
    "</style>";

}  // namespace

void ProfileWeb::start() {
  // Starting mDNS runs in the UI loop; its duration is logged below, so a
  // stutter of the screen right after connecting can be traced (#190).
  const uint32_t mdnsStart = millis();
  if (MDNS.begin(kHostname)) MDNS.addService("http", "tcp", 80);
  const uint32_t mdnsMs = millis() - mdnsStart;
  // The PIN page itself is open; every other page needs the PIN first.
  server_.on("/login", HTTP_GET, [this]() { handleLogin(); });
  server_.on("/login", HTTP_POST, [this]() { handleLoginPost(); });
  server_.on("/logout", HTTP_POST, [this]() { handleLogout(); });
  server_.on("/", HTTP_GET, [this]() { guarded(&ProfileWeb::handleList); });
  server_.on("/edit", HTTP_GET, [this]() { guarded(&ProfileWeb::handleEdit); });
  server_.on("/save", HTTP_POST, [this]() { guarded(&ProfileWeb::handleSave); });
  server_.on("/activate", HTTP_POST, [this]() { guarded(&ProfileWeb::handleActivate); });
  server_.on("/delete", HTTP_GET, [this]() { guarded(&ProfileWeb::handleDeleteConfirm); });
  server_.on("/delete", HTTP_POST, [this]() { guarded(&ProfileWeb::handleDelete); });
  server_.on("/pin", HTTP_GET, [this]() { guarded(&ProfileWeb::handlePin); });
  server_.on("/pin", HTTP_POST, [this]() { guarded(&ProfileWeb::handlePinPost); });
  server_.onNotFound([this]() { redirectHome(); });
  WebPin::collectHeaders(server_);
  server_.begin();
  running_ = true;
  Serial.printf("Profile web: http://%s.local (%s), mDNS start %lu ms\n", kHostname,
                WiFi.localIP().toString().c_str(), (unsigned long)mdnsMs);
}

void ProfileWeb::stop() {
  server_.stop();
  MDNS.end();
  running_ = false;
}

void ProfileWeb::update(bool wifiConnected) {
  if (wifiConnected && !running_) start();
  if (!wifiConnected && running_) stop();
  pin_.update();
  if (running_) server_.handleClient();
}

void ProfileWeb::guarded(void (ProfileWeb::*handler)()) {
  if (pin_.authorized(server_)) {
    (this->*handler)();
    return;
  }
  String url = "/login";
  const String path = server_.uri();
  // Come back to the same page afterwards, when it is a plain GET without
  // arguments (a form or an edit link starts again from the overview).
  if (server_.method() == HTTP_GET && server_.args() == 0 && path != "/" &&
      webpin::safeNextPath(path.c_str())) {
    url += "?next=" + path;
  }
  server_.sendHeader("Location", url);
  server_.send(303);
}

void ProfileWeb::handleLogin() {
  String next = server_.arg("next");
  if (!webpin::safeNextPath(next.c_str())) next = "/";
  if (pin_.authorized(server_)) {
    server_.sendHeader("Location", next);
    server_.send(303);
    return;
  }
  String body;
  const uint32_t wait = pin_.secondsLeft();
  const String e = server_.arg("e");
  if (wait > 0) {
    body += "<div class=\"msg err\">Too many wrong PINs. Try again in " + String(wait) +
            " seconds.</div>";
  } else if (e == "wrong") {
    body += "<div class=\"msg err\">That PIN is not right.</div>";
  } else if (e == "invalid") {
    body += "<div class=\"msg err\">Enter the 6 digits.</div>";
  }
  body += "<p>Enter the PIN of this Flight Radar. To see it, hold your finger on the "
          "clock screen of the board for a moment.</p>"
          "<form method=\"post\" action=\"/login\">"
          "<input type=\"hidden\" name=\"next\" value=\"" + esc(next) + "\">"
          "<label>PIN</label><input name=\"pin\" inputmode=\"numeric\" "
          "autocomplete=\"off\" maxlength=\"7\" required autofocus>"
          "<button class=\"primary\">Continue</button></form>"
          "<p class=\"sub\">This browser stays logged in for 30 days or until the "
          "board restarts.</p>";
  sendPage("Flight Radar", body, wait > 0 ? 429 : 200);
}

void ProfileWeb::handleLoginPost() {
  String next = server_.arg("next");
  if (!webpin::safeNextPath(next.c_str())) next = "/";
  const WebPin::Login result = pin_.login(server_, server_.arg("pin"));
  String url;
  switch (result) {
    case WebPin::Login::Ok: url = next; break;
    case WebPin::Login::Wrong: url = "/login?e=wrong&next=" + next; break;
    case WebPin::Login::Invalid: url = "/login?e=invalid&next=" + next; break;
    case WebPin::Login::Locked: url = "/login?next=" + next; break;
  }
  server_.sendHeader("Location", url);
  server_.send(303);
}

void ProfileWeb::handleLogout() {
  pin_.logout(server_);
  server_.sendHeader("Location", "/login");
  server_.send(303);
}

// Protected like the other actions: guarded() needs the session cookie, and
// browsers do not send that with a request from another site (SameSite=Strict).
// The typed PINs only travel in the body of the POST, never in a URL or back
// in a page: after a mistake the form is empty.
void ProfileWeb::handlePin() {
  const String e = server_.arg("e");
  const uint32_t wait = pin_.secondsLeft();
  String err;
  if (wait > 0) {
    err = "Too many wrong PINs. Try again in " + String(wait) + " seconds.";
  } else if (e == "new") {
    err = "The new PIN must be 6 digits.";
  } else if (e == "different") {
    err = "The two new PINs are not the same.";
  } else if (e == "easy") {
    err = "That PIN is too easy to guess. Do not use six equal digits or a row like 123456.";
  } else if (e == "current") {
    err = "Enter the 6 digits of the current PIN.";
  } else if (e == "wrong") {
    err = "The current PIN is not right.";
  } else if (e == "store") {
    err = "The new PIN could not be saved. The current PIN still works.";
  }
  String body;
  if (err.length()) body += "<div class=\"msg err\">" + err + "</div>";
  const auto field = [&body](const char* label, const char* name) {
    body += String("<label>") + label + "</label><input name=\"" + name +
            "\" type=\"password\" inputmode=\"numeric\" autocomplete=\"off\" "
            "maxlength=\"7\" required>";
  };
  body += "<form method=\"post\" action=\"/pin\">";
  field("Current PIN", "current");
  field("New PIN (6 digits)", "new");
  field("New PIN again", "repeat");
  body += "<button class=\"primary\">Change PIN</button>"
          "<a class=\"btn\" href=\"/\">Cancel</a></form>"
          "<p class=\"sub\">To see the current PIN, hold your finger on the clock screen of "
          "the board for a moment. Other phones and browsers have to log in again after the "
          "change.</p>";
  sendPage("Change PIN", body, wait > 0 ? 429 : 200);
}

void ProfileWeb::handlePinPost() {
  const char* error = "";
  switch (pin_.change(server_, server_.arg("current"), server_.arg("new"),
                      server_.arg("repeat"))) {
    case webpin::PinChange::Ok: redirectHome("pin"); return;
    case webpin::PinChange::NewInvalid: error = "?e=new"; break;
    case webpin::PinChange::Different: error = "?e=different"; break;
    case webpin::PinChange::TooEasy: error = "?e=easy"; break;
    case webpin::PinChange::CurrentInvalid: error = "?e=current"; break;
    case webpin::PinChange::CurrentWrong: error = "?e=wrong"; break;
    case webpin::PinChange::NotStored: error = "?e=store"; break;
    case webpin::PinChange::Locked: break;  // The page shows the seconds left
  }
  server_.sendHeader("Location", String("/pin") + error);
  server_.send(303);
}

String webPage(const String& title, const String& body) {
  String html = "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
                "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                "<title>";
  html += esc(title);
  html += "</title>";
  html += kStyle;
  html += "</head><body><h1>";
  html += esc(title);
  html += "</h1>";
  html += body;
  html += "</body></html>";
  return html;
}

void ProfileWeb::sendPage(const String& title, const String& body, int status) {
  server_.send(status, "text/html; charset=utf-8", webPage(title, body));
}

void ProfileWeb::redirectHome(const String& message) {
  String url = "/";
  if (message.length() > 0) url += "?m=" + message;
  server_.sendHeader("Location", url);
  server_.send(303);
}

bool ProfileWeb::indexArg(const char* name, size_t& index) {
  if (!server_.hasArg(name)) return false;
  String v = server_.arg(name);
  if (v.length() == 0) return false;
  for (size_t i = 0; i < v.length(); i++) {
    if (!isDigit(v[i])) return false;
  }
  index = (size_t)v.toInt();
  return index < store_.profiles().size();
}

void ProfileWeb::handleList() {
  String body;
  String m = server_.arg("m");
  if (m == "saved") body += "<div class=\"msg\">Profile saved.</div>";
  if (m == "deleted") body += "<div class=\"msg\">Profile deleted.</div>";
  if (m == "active") body += "<div class=\"msg\">Profile is now active.</div>";
  if (m == "pin") {
    body += "<div class=\"msg\">PIN changed. Other phones and browsers have to log in "
            "again.</div>";
  }
  if (m == "error") body += "<div class=\"msg err\">That did not work.</div>";

  const auto& profiles = store_.profiles();
  if (profiles.empty()) body += "<p class=\"sub\">No profiles yet.</p>";
  for (size_t i = 0; i < profiles.size(); i++) {
    const Profile& p = profiles[i];
    bool isActive = (int)i == store_.activeIndex();
    body += isActive ? "<div class=\"card active\">" : "<div class=\"card\">";
    body += "<strong>" + esc(p.name) + "</strong>";
    if (isActive) body += "<span class=\"badge\">Active</span>";
    body += "<div class=\"sub\">";
    body += p.postcode.length() ? esc(p.postcode) : String("No postcode");
    body += " &middot; " + String(p.rangeKm) + " km</div>";
    if (p.ssid.length()) body += "<div class=\"sub\">Wi-Fi: " + esc(p.ssid) + "</div>";
    body += "<a class=\"btn\" href=\"/edit?i=" + String(i) + "\">Edit</a>";
    if (!isActive) {
      body += "<form method=\"post\" action=\"/activate\" style=\"display:inline\">"
              "<input type=\"hidden\" name=\"i\" value=\"" + String(i) + "\">"
              "<button>Make active</button></form>";
      body += "<a class=\"btn danger\" href=\"/delete?i=" + String(i) + "\">Delete</a>";
    }
    body += "</div>";
  }
  if (profiles.size() < PROFILE_MAX_COUNT) {
    body += "<a class=\"btn primary\" href=\"/edit\">Add profile</a>";
  } else {
    body += "<p class=\"sub\">Maximum of " + String((unsigned)PROFILE_MAX_COUNT) +
            " profiles reached.</p>";
  }
  body += "<p class=\"sub\"><a href=\"/update\" style=\"color:#9aa7b4\">Firmware update</a></p>";
  body += "<form method=\"post\" action=\"/logout\"><a class=\"btn\" href=\"/pin\">Change PIN</a>"
          "<button>Log out</button></form>";
  sendPage("Location profiles", body);
}

void ProfileWeb::handleEdit() {
  size_t index = 0;
  bool editing = server_.hasArg("i");
  if (editing && !indexArg("i", index)) {
    redirectHome("error");
    return;
  }
  Profile p;
  if (editing) p = store_.profiles()[index];
  String code = server_.arg("e");
  String err;
  if (code == "name") err = "Enter a name of up to 24 characters.";
  if (code == "postcode") err = "Enter a postcode like 1234 AB.";
  if (code == "range") err = "Choose a range of 20, 40 or 80 km.";
  if (code == "ssid") err = "Wi-Fi name is too long.";
  if (code == "notfound") err = geocoder::errorText(geocoder::Result::NotFound);
  if (code == "lookup") err = geocoder::errorText(geocoder::Result::BadResponse);

  String body;
  if (err.length()) body += "<div class=\"msg err\">" + esc(err) + "</div>";
  body += "<form method=\"post\" action=\"/save\">";
  if (editing) body += "<input type=\"hidden\" name=\"i\" value=\"" + String(index) + "\">";
  body += "<label>Name</label><input name=\"name\" maxlength=\"24\" required value=\"" +
          esc(p.name) + "\">";
  body += "<label>Postcode</label><input name=\"postcode\" maxlength=\"20\" "
          "placeholder=\"1234 AB\" required value=\"" + esc(p.postcode) + "\">";
  body += "<label>Range</label><select name=\"range\">";
  for (uint8_t r : PROFILE_RANGES_KM) {
    body += "<option value=\"" + String(r) + "\"";
    if (r == p.rangeKm) body += " selected";
    body += ">" + String(r) + " km</option>";
  }
  body += "</select>";
  body += "<label>Wi-Fi network (optional)</label><input name=\"ssid\" maxlength=\"32\" value=\"" +
          esc(p.ssid) + "\">";
  body += "<label>Wi-Fi password</label><input name=\"password\" type=\"password\" "
          "maxlength=\"63\" autocomplete=\"new-password\" placeholder=\"" +
          String(editing && p.password.length() ? "Leave empty to keep the current one" : "") +
          "\">";
  body += "<button class=\"primary\">Save</button><a class=\"btn\" href=\"/\">Cancel</a>";
  body += "</form>";
  sendPage(editing ? "Edit profile" : "New profile", body);
}

void ProfileWeb::handleSave() {
  size_t index = 0;
  bool editing = server_.hasArg("i");
  if (editing && !indexArg("i", index)) {
    redirectHome("error");
    return;
  }
  Profile p;
  if (editing) p = store_.profiles()[index];

  String name = server_.arg("name");
  name.trim();
  String postcode;
  String ssid = server_.arg("ssid");
  ssid.trim();
  long range = server_.arg("range").toInt();

  String error;
  if (name.length() == 0 || name.length() > profilecore::kNameMaxBytes) {
    error = "name";
  } else if (!normalisePostcode(server_.arg("postcode"), postcode)) {
    error = "postcode";
  } else if (!profileRangeValid((uint8_t)range)) {
    error = "range";
  } else if (ssid.length() > 32) {
    error = "ssid";
  }
  if (error.length()) {
    // Show the form again with a message. The user retypes the fields.
    server_.sendHeader("Location", String("/edit?") +
                                       (editing ? "i=" + String(index) + "&" : String()) +
                                       "e=" + error);
    server_.send(303);
    return;
  }

  // Look up the coordinates once and keep them in the profile. Only when the
  // postcode changed or the profile has no coordinates yet.
  if (postcode != p.postcode || (p.lat == 0.0f && p.lon == 0.0f)) {
    float lat = 0.0f, lon = 0.0f;
    geocoder::Result r = geocodePostcode(postcode, lat, lon);
    if (r != geocoder::Result::Ok) {
      server_.sendHeader("Location", String("/edit?") +
                                         (editing ? "i=" + String(index) + "&" : String()) +
                                         "e=" + (r == geocoder::Result::NotFound ? "notfound" : "lookup"));
      server_.send(303);
      return;
    }
    p.lat = lat;
    p.lon = lon;
  }
  p.name = name;
  p.postcode = postcode;
  p.rangeKm = (uint8_t)range;
  p.ssid = ssid;
  String password = server_.arg("password");
  if (password.length() > 0 || ssid.length() == 0) p.password = password;

  bool ok = editing ? store_.update(index, p) : store_.add(p) >= 0;
  if (ok && changed_) changed_();
  redirectHome(ok ? "saved" : "error");
}

void ProfileWeb::handleActivate() {
  size_t index = 0;
  if (!indexArg("i", index) || !store_.setActive(index)) {
    redirectHome("error");
    return;
  }
  redirectHome("active");
}

void ProfileWeb::handleDeleteConfirm() {
  size_t index = 0;
  // The active profile cannot be deleted.
  if (!indexArg("i", index) || (int)index == store_.activeIndex()) {
    redirectHome("error");
    return;
  }
  const Profile& p = store_.profiles()[index];
  String body = "<p>Delete <strong>" + esc(p.name) + "</strong>? This cannot be undone.</p>"
                "<form method=\"post\" action=\"/delete\">"
                "<input type=\"hidden\" name=\"i\" value=\"" + String(index) + "\">"
                "<button class=\"danger\">Delete</button>"
                "<a class=\"btn\" href=\"/\">Cancel</a></form>";
  sendPage("Delete profile", body);
}

void ProfileWeb::handleDelete() {
  size_t index = 0;
  if (!indexArg("i", index) || (int)index == store_.activeIndex() ||
      !store_.remove(index)) {
    redirectHome("error");
    return;
  }
  if (changed_) changed_();
  redirectHome("deleted");
}
