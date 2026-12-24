#pragma once

// HTML for the setup portal: one page, four steps (T1 to T4 in the design).
// Plain HTML and a little JavaScript, no external files, so it works while
// the phone has no internet.

#include <algorithm>
#include <string>
#include <vector>

#include "portal_core.h"

namespace portal {

inline std::string htmlEscape(const std::string& in) {
  std::string out;
  for (char c : in) {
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

// Shown while the board looks for networks. Reloads itself until the list is
// there. The board scans on other channels meanwhile, so the phone can lose
// the connection for a moment.
inline std::string scanPage(const std::string& apName) {
  return "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
         "<meta name=\"viewport\" content=\"width=device-width,"
         "initial-scale=1\"><meta http-equiv=\"refresh\" content=\"3;url=/\">"
         "<title>Flight Radar setup</title></head>"
         "<body style=\"font-family:sans-serif;background:#0b0f0c;"
         "color:#e8ffee;padding:16px\"><h1 style=\"color:#00ff66;"
         "font-size:22px\">Flight Radar setup</h1>"
         "<h2>Looking for Wi-Fi networks</h2>"
         "<p>This takes about 10 seconds. Does your phone disconnect? Connect "
         "to <b>" + htmlEscape(apName) + "</b> again and open 4.3.2.1.</p>"
         "<p><a style=\"color:#00ff66\" href=\"/\">Reload</a></p></body></html>";
}

// The characters that postcode::isBlank() skips, as a JavaScript character class.
constexpr const char* kBlankClass =
    "[\\u0000-\\u0020\\u007f-\\u00a0\\u00ad\\u061c\\u1680\\u180e\\u2000-\\u200f"
    "\\u2028-\\u202f\\u205f-\\u206f\\u3000\\ufeff]";

// Line for a message below a field, invisible while it is empty.
inline std::string errorLine(const char* id, const FormError& error, Field field) {
  return std::string("<p class=\"err\" id=\"") + id + "\">" +
         (error.field == field ? htmlEscape(error.message) : "") + "</p>";
}

// The page checks every field itself before it sends the form. When the board
// still finds a mistake, the page comes back with `error` and what was
// `entered`, and opens at the step with the mistake. The password is never
// sent back: the page asks for it again.
inline std::string setupPage(const std::vector<PortalNetwork>& networks,
                             const FormError& error = {},
                             const SetupResult& entered = {}) {
  const int step = error.field == Field::Password ? 2
                   : error.field == Field::Postcode || error.field == Field::Name ? 3
                                                                                 : 1;
  const bool again = !error.ok() && !entered.password.empty();
  const std::string name =
      trim(entered.profileName).empty() ? "Home" : entered.profileName;
  auto stepDiv = [step](int n) {
    return "<div class=\"step" + std::string(n == step ? " on" : "") + "\" id=\"s" +
           std::to_string(n) + "\">";
  };

  std::string h =
      "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
      "<title>Flight Radar setup</title><style>"
      "body{font-family:sans-serif;background:#0b0f0c;color:#e8ffee;margin:0;"
      "padding:16px;max-width:480px;margin:auto}"
      "h1{color:#00ff66;font-size:22px}"
      ".step{display:none}.step.on{display:block}"
      "label.net{display:flex;justify-content:space-between;padding:12px;"
      "margin:6px 0;background:#18221b;border-radius:8px}"
      "input[type=text],input[type=password]{width:100%;box-sizing:border-box;"
      "padding:12px;font-size:16px;margin:6px 0;border-radius:8px;border:0}"
      "button{width:100%;padding:14px;font-size:16px;margin-top:12px;border:0;"
      "border-radius:8px;background:#00ff66;color:#000}"
      "button.s{background:#333;color:#fff}"
      ".err{color:#ff6666;margin:4px 0}p:empty{display:none}"
      "</style></head><body><h1>Flight Radar setup</h1><p id=\"note\">";
  if (again) {
    h += "You need to type the Wi-Fi password again: the radar never sends it "
         "back to this page.";
  }
  h += "</p><form method=\"post\" action=\"/save\" id=\"f\">";

  // Step 1: choose a network.
  h += stepDiv(1) + "<h2>1. Choose Wi-Fi</h2>";
  auto addNetwork = [&h, &entered](const std::string& ssid, const std::string& signal) {
    h += "<label class=\"net\"><span><input type=\"radio\" name=\"ssid\" "
         "value=\"" + htmlEscape(ssid) + "\"" +
         (ssid == entered.ssid ? " checked" : "") + "> " + htmlEscape(ssid) +
         "</span><span>" + signal + "</span></label>";
  };
  // The network chosen before stays, also when a later scan missed it.
  const bool missing =
      !trim(entered.ssid).empty() && entered.ssid.size() <= 32 &&
      std::none_of(networks.begin(), networks.end(),
                   [&](const PortalNetwork& n) { return n.ssid == entered.ssid; });
  if (missing) addNetwork(entered.ssid, "your choice");
  for (const auto& n : networks) {
    addNetwork(n.ssid, std::string(signalBars(n.rssi), '|') + " " +
                           std::to_string(n.rssi) + " dBm");
  }
  if (networks.empty() && !missing) h += "<p>No networks found.</p>";
  h += errorLine("e1", error, Field::Network);
  if (!networks.empty() || missing) {
    h += "<button type=\"button\" onclick=\"chosen()\">Next</button>";
  }
  h += "<button type=\"button\" class=\"s\" "
       "onclick=\"location.href='/?rescan=1'\">Scan again</button></div>";

  // Step 2: password.
  h += stepDiv(2) + "<h2>2. Password</h2>"
       "<input type=\"password\" name=\"password\" id=\"pw\" "
       "autocomplete=\"off\" placeholder=\"Wi-Fi password\">" +
       errorLine("e2", error, Field::Password) +
       "<label><input type=\"checkbox\" onclick=\"pw.type=this.checked?"
       "'text':'password'\"> Show password</label>"
       "<button type=\"button\" onclick=\"typed()\">Next</button>"
       "<button type=\"button\" class=\"s\" onclick=\"go(1)\">Back</button>"
       "</div>";

  // Step 3: postcode and profile name. The postcode field has room for spaces
  // that are typed or pasted along; they are removed before the check.
  h += stepDiv(3) + "<h2>3. Location</h2>"
       "<input type=\"text\" name=\"postcode\" id=\"pc\" "
       "placeholder=\"Postcode, 1234 AB\" value=\"" + htmlEscape(entered.postcode) +
       "\" maxlength=\"20\" autocomplete=\"postal-code\">" +
       errorLine("e3", error, Field::Postcode) +
       "<input type=\"text\" name=\"name\" id=\"nm\" placeholder=\"Profile name\" "
       "value=\"" + htmlEscape(name) + "\" maxlength=\"24\">" +
       errorLine("e4", error, Field::Name) +
       "<button type=\"submit\">Save</button>"
       "<button type=\"button\" class=\"s\" onclick=\"go(2)\">Back</button>"
       "</div></form>";

  // Old JavaScript only: the captive portal browsers of phones can be old.
  // The checks are those of validate(), which counts bytes, not characters.
  h += "<script>function el(i){return document.getElementById(i);}"
       "var pw=el('pw'),pc=el('pc'),nm=el('nm'),at=" + std::to_string(step) +
       ",again=" + (again ? "true" : "false") + ";"
       "function go(n){at=n;for(var i=1;i<=3;i++)"
       "el('s'+i).className='step'+(i==n?' on':'');}"
       "function say(i,t){el('e'+i).textContent=t;return !t;}"
       "function size(t){return unescape(encodeURIComponent(t)).length;}"
       "function okNet(){return say(1,document.querySelector("
       "'input[name=ssid]:checked')?'':'Choose a network first.');}"
       // An empty password is right for an open network, so ask only once.
       "function okPw(){var n=size(pw.value);"
       "if(!n&&again){again=false;return say(2,'Type the Wi-Fi password again. "
       "Leave it empty only for a network without a password.');}"
       "if(n&&(n<8||n>63))return say(2,'" + kPasswordError + "');"
       "again=false;el('note').textContent='';return say(2,'');}"
       "function okPc(){var t=pc.value.replace(/" + kBlankClass + "/g,'');"
       "if(!/^[1-9][0-9]{3}[A-Za-z]{2}$/.test(t))return say(3,'" + kPostcodeError + "');"
       "pc.value=t.slice(0,4)+' '+t.slice(4).toUpperCase();return say(3,'');}"
       "function okNm(){return say(4,size(nm.value.replace("
       "/^[ \\t\\r\\n]+|[ \\t\\r\\n]+$/g,''))>24?'" + kNameError + "':'');}"
       "function chosen(){if(okNet())go(2);}"
       "function typed(){if(okPw())go(3);else pw.focus();}"
       // The Enter key of the phone submits from every step: then do "Next".
       "el('f').onsubmit=function(){"
       "if(at==1){chosen();return false;}"
       "if(at==2){typed();return false;}"
       "var a=okPc(),b=okNm();"
       "if(!a||!b){(a?nm:pc).focus();return false;}"
       "if(!okNet()){go(1);return false;}"
       "if(!okPw()){go(2);pw.focus();return false;}"
       "return true;};"
       "</script></body></html>";
  return h;
}

// Step 4: done screen.
inline std::string donePage(const std::string& ssid) {
  return "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
         "<meta name=\"viewport\" content=\"width=device-width,"
         "initial-scale=1\"><title>Done</title></head>"
         "<body style=\"font-family:sans-serif;background:#0b0f0c;"
         "color:#e8ffee;padding:16px\"><h1 style=\"color:#00ff66\">"
         "4. Done</h1><p>The radar is now connecting to <b>" +
         htmlEscape(ssid) +
         "</b>. You can close this page.</p></body></html>";
}

}  // namespace portal
