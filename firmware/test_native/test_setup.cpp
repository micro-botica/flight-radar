// First-time setup: setup portal and postcode lookup.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/data/geocoder_core.h"
#include "../src/setup/portal_core.h"
#include "../src/setup/portal_pages.h"
#include "test_check.h"

static void testGeocoder() {
  CHECK(geocoder::requestPath("1012 AB") ==
        "/bzk/locatieserver/search/v3_1/free?q=postcode:1012AB"
        "&fq=type:postcode&rows=1&fl=centroide_ll");
  CHECK(geocoder::requestPath("0123 AB").empty());
  CHECK(geocoder::requestPath("1234").empty());
  CHECK(geocoder::requestPath("1234 A1").empty());
  float lat = 0, lon = 0;
  const char* ok =
      "{\"response\":{\"numFound\":1,\"docs\":[{\"centroide_ll\":"
      "\"POINT(4.89707 52.37403)\"}]}}";
  CHECK(geocoder::parseResponse(ok, lat, lon) == geocoder::Result::Ok);
  CHECK(lat > 52.37f && lat < 52.38f);
  CHECK(lon > 4.89f && lon < 4.90f);
  CHECK(geocoder::parseResponse("{\"response\":{\"numFound\":0,\"docs\":[]}}",
                                lat, lon) == geocoder::Result::NotFound);
  CHECK(geocoder::parseResponse("<html>", lat, lon) == geocoder::Result::BadResponse);
  CHECK(geocoder::parseResponse("{\"centroide_ll\":\"POINT(x y)\"}", lat, lon) ==
        geocoder::Result::BadResponse);
  CHECK(geocoder::parseResponse("{\"centroide_ll\":\"POINT(10 20)\"}", lat, lon) ==
        geocoder::Result::BadResponse);
}

static void testPortalApName() {
  const uint8_t mac[6] = {0x10, 0x20, 0x30, 0x40, 0xAB, 0x0F};
  CHECK(portal::apName(mac) == "Radar-AB0F");
}

static void testPortalQrPayload() {
  CHECK(portal::wifiQrPayload("Radar-AB0F", "K7MPX4RQ2H") ==
        "WIFI:T:WPA;S:Radar-AB0F;P:K7MPX4RQ2H;;");
  CHECK(portal::wifiQrPayload("Radar-AB0F", "") == "WIFI:T:nopass;S:Radar-AB0F;;");
  CHECK(portal::escapeWifiField("a;b:c") == "a\\;b\\:c");
  CHECK(portal::escapeWifiField("x\\y,\"z") == "x\\\\y\\,\\\"z");
  // Special characters in the password are escaped too.
  CHECK(portal::wifiQrPayload("My;Net", "pa:ss;w,rd") ==
        "WIFI:T:WPA;S:My\\;Net;P:pa\\:ss\\;w\\,rd;;");
}

// Returns the values of a list in turn, as a stand-in for esp_random().
struct FixedRandom {
  std::vector<uint32_t> values;
  size_t pos = 0;
  uint32_t operator()() { return values[pos++ % values.size()]; }
};

static void testPortalPassword() {
  const std::string alphabet = portal::kApPasswordAlphabet;
  CHECK(alphabet.size() == 23);
  for (char c : alphabet) CHECK(c >= 'a' && c <= 'z');
  for (char c : std::string("0O1lIoi")) CHECK(alphabet.find(c) == std::string::npos);
  for (char c : alphabet) CHECK(portal::escapeWifiField(std::string(1, c)).size() == 1);

  // Each value picks the character at value % 23.
  FixedRandom seq{{0, 1, 2, 22, 23, 24, 8, 9}};
  CHECK(portal::makePassword(seq) == "abczabjk");

  // Shown in groups of four.
  CHECK(portal::displayPassword("abczabjk") == "abcz abjk");
  CHECK(portal::displayPassword("abc") == "abc");
  CHECK(portal::displayPassword("").empty());

  // Default length 8, kept between 8 and 63 for WPA2.
  FixedRandom zeros{{0}};
  CHECK(portal::makePassword(zeros).size() == portal::kApPasswordLength);
  CHECK(portal::kApPasswordLength >= 8);
  CHECK(portal::makePassword(zeros, 3).size() == 8);
  CHECK(portal::makePassword(zeros, 100).size() == 63);
  CHECK(portal::makePassword(zeros, 10, "").empty());

  // Values at the top of the 32-bit range would favour the first characters
  // of a 3-letter alphabet, so they are drawn again.
  FixedRandom top{{0xFFFFFFFFu, 4, 0xFFFFFFFFu, 5}};
  CHECK(portal::makePassword(top, 8, "abc") == "bcbcbcbc");

  // Every character comes from the alphabet.
  uint32_t state = 12345;
  auto lcg = [&state]() { return state = state * 1664525u + 1013904223u; };
  for (int i = 0; i < 50; i++) {
    for (char c : portal::makePassword(lcg)) {
      CHECK(alphabet.find(c) != std::string::npos);
    }
  }
}

static void testPortalCleanScan() {
  std::vector<PortalNetwork> raw = {
      {"Home", -70}, {"", -40}, {"Cafe", -50}, {"Home", -60}};
  auto out = portal::cleanScan(raw);
  CHECK(out.size() == 2);
  CHECK(out[0].ssid == "Cafe");
  CHECK(out[1].ssid == "Home" && out[1].rssi == -60);
  CHECK(portal::signalBars(-50) == 4 && portal::signalBars(-90) == 0);
}

static void testPostcode() {
  puts("setup: a postcode may hold spaces and invisible characters");
  using postcode::normalize;
  CHECK(normalize("1234ab") == "1234 AB");
  CHECK(normalize(" 1234 AB ") == "1234 AB");
  CHECK(normalize("9999 ZZ") == "9999 ZZ");
  CHECK(normalize("1234  AB\t\r\n") == "1234 AB");
  CHECK(normalize("1234\xC2\xA0" "AB") == "1234 AB");                 // No-break space
  CHECK(normalize("1234\xE2\x80\xAF" "AB") == "1234 AB");             // Narrow one
  CHECK(normalize("\xE2\x80\x8B" "1234 AB\xE2\x80\x8D") == "1234 AB");  // Zero width
  CHECK(normalize("\xE2\x80\xAA" "1234 AB\xE2\x80\xAC") == "1234 AB");  // Direction
  CHECK(normalize("\xEF\xBB\xBF" "1234\xC2\xAD" "AB") == "1234 AB");  // BOM, soft hyphen
  for (const char* bad :
       {"", " ", "0123 AB", "12345", "1234", "1234 A", "1234 A1", "1234 ABC", "12a4 AB",
        "1234-AB", "1234 \xC3\x84" "B", "\xEF\xBC\x91" "234 AB", "1234 AB\xF0\x9F\x99\x82",
        // Broken UTF-8.
        "1234 AB\xC2", "1234 AB\xE2\x80", "1234 AB\xA0", "\xC2" "1234 AB"}) {
    CHECK(normalize(bad).empty());
  }
}

static void testPortalValidate() {
  using portal::Field;
  SetupResult out;
  CHECK(portal::validate({"Net", "password1", "1234\xC2\xA0" "ab", ""}, out).ok());
  CHECK(out.postcode == "1234 AB" && out.profileName == "Home");
  CHECK(portal::validate({"", "", "1234 AB", "x"}, out).field == Field::Network);
  CHECK(portal::validate({"Net", "short", "1234 AB", "x"}, out).field == Field::Password);
  CHECK(portal::validate({"Net", "", "1234 AB", "x"}, out).ok());  // open
  const auto error = portal::validate({"Net", "", "nope", "x"}, out);
  CHECK(error.field == Field::Postcode && error.message == portal::kPostcodeError);
  CHECK(portal::validate({"Net", "", "1234 AB", std::string(25, 'x')}, out).field == Field::Name);
}

static void testPortalPageEscapes() {
  std::string page = portal::setupPage({{"<b>\"x", -50}});
  CHECK(page.find("<b>\"x") == std::string::npos);
  CHECK(page.find("&lt;b&gt;&quot;x") != std::string::npos);
  CHECK(portal::donePage("A&B").find("A&amp;B") != std::string::npos);
}

static void testPortalPageKeepsInput() {
  puts("setup: after a mistake the page keeps the input and opens at that step");
  using portal::Field;
  auto has = [](const std::string& page, const char* text) {
    return page.find(text) != std::string::npos;
  };
  const std::vector<PortalNetwork> list = {{"Cafe", -50}, {"Home", -60}};

  const std::string fresh = portal::setupPage(list);
  CHECK(has(fresh, "class=\"step on\" id=\"s1\"") && has(fresh, "again=false"));
  CHECK(!has(fresh, " checked>") && !has(fresh, "your choice"));
  CHECK(has(fresh, "value=\"Home\" maxlength=\"24\"") && has(fresh, "<p id=\"note\"></p>"));

  const portal::FormError postcode{Field::Postcode, portal::kPostcodeError};
  std::string page =
      portal::setupPage(list, postcode, {"Home", "topsecret1", "12\"><i>", "Mum & 'me'"});
  CHECK(has(page, "class=\"step\" id=\"s1\"") && has(page, "class=\"step on\" id=\"s3\""));
  CHECK(has(page, "value=\"Home\" checked>") && !has(page, "value=\"Cafe\" checked>"));
  CHECK(has(page, "value=\"12&quot;&gt;&lt;i&gt;\"") && !has(page, "<i>"));
  CHECK(has(page, "value=\"Mum &amp; &#39;me&#39;\""));
  CHECK(has(page, "id=\"e3\">Enter a valid postcode") && has(page, "id=\"e2\"></p>"));
  // The password itself is never in the page; the page asks for it again.
  CHECK(!has(page, "topsecret1"));
  CHECK(has(page, "again=true") && has(page, "type the Wi-Fi password again"));

  // An open network has no password to type again.
  page = portal::setupPage(list, postcode, {"Home", "", "x", ""});
  CHECK(has(page, "again=false") && has(page, "<p id=\"note\"></p>"));
  CHECK(has(page, "value=\"Home\" maxlength=\"24\""));

  page = portal::setupPage(list, {Field::Password, portal::kPasswordError},
                           {"Home", "short77", "1234 AB", "x"});
  CHECK(has(page, "class=\"step on\" id=\"s2\"") && !has(page, "short77"));
  CHECK(has(page, "id=\"e2\">The password must"));
  page = portal::setupPage(list, {Field::Name, portal::kNameError}, {"Home", "", "1234 AB", "x"});
  CHECK(has(page, "class=\"step on\" id=\"s3\"") && has(page, "id=\"e4\">The profile name"));
  page = portal::setupPage(list, {Field::Network, "Choose."}, {"", "", "1234 AB", "x"});
  CHECK(has(page, "class=\"step on\" id=\"s1\"") && has(page, "id=\"e1\">Choose."));
  CHECK(!has(page, "your choice") && !has(page, " checked>"));

  // A chosen network that is gone from the list stays, escaped and chosen.
  for (const auto& networks : {list, std::vector<PortalNetwork>{}}) {
    page = portal::setupPage(networks, postcode, {"A<b>&\"", "", "x", "x"});
    CHECK(has(page, "value=\"A&lt;b&gt;&amp;&quot;\" checked>") && has(page, "your choice"));
    CHECK(has(page, "chosen()\">Next") && !has(page, "No networks found."));
  }
}

static void testPortalPageNetworks() {
  puts("setup: Next needs a network, Scan again is always there");
  const std::string empty = portal::setupPage({});
  CHECK(empty.find("No networks found.") != std::string::npos);
  CHECK(empty.find("chosen()\">Next") == std::string::npos);
  CHECK(empty.find("/?rescan=1") != std::string::npos);
  const std::string list = portal::setupPage({{"Home", -50}});
  CHECK(list.find("No networks found.") == std::string::npos);
  CHECK(list.find("chosen()\">Next") != std::string::npos);
  CHECK(list.find("/?rescan=1") != std::string::npos);
  // The waiting page reloads the list, without asking for another scan.
  const std::string wait = portal::scanPage("Radar-0001");
  CHECK(wait.find("content=\"3;url=/\"") != std::string::npos);
  CHECK(wait.find("rescan") == std::string::npos);
  CHECK(wait.find("Radar-0001") != std::string::npos);
}

static void testPortalScan() {
  puts("setup: the network scan runs in the background and tries again");
  portal::PortalScan s;
  CHECK(!s.active() && !s.shouldStart(0) && !s.finished(3, 0));
  // Normal: start, wait, result.
  s.begin();
  CHECK(s.active() && s.shouldStart(1000));
  s.started(true, 1000);
  CHECK(!s.shouldStart(1000));
  CHECK(!s.finished(-1, 9400));  // 8.4 s on the board with a phone connected
  CHECK(s.finished(4, 9401) && !s.active());

  // A scan that was cut short finds nothing: again after a second.
  s.begin();
  s.started(true, 1000);
  CHECK(!s.finished(0, 2000) && s.active());
  CHECK(!s.shouldStart(2999) && s.shouldStart(3000));
  s.started(true, 3000);
  CHECK(s.finished(2, 5000) && !s.active());

  // Really nothing: an empty list after three scans.
  s.begin();
  for (int i = 0; i < 2; i++) {
    s.started(true, 0);
    CHECK(!s.finished(0, 100));
  }
  s.started(true, 0);
  CHECK(s.finished(0, 100) && !s.active());

  // No answer in time, three times: over, without a result to read. Also
  // over the wrap of the millisecond counter.
  s.begin();
  for (int i = 0; i < 2; i++) {
    s.started(true, 0xFFFFFF00u);
    CHECK(!s.finished(-2, 0xFFFFFF00u + 11999));
    CHECK(!s.finished(-2, 0xFFFFFF00u + 12000) && s.active());
  }
  s.started(true, 0xFFFFFF00u);
  CHECK(!s.finished(-2, 0xFFFFFF00u + 12000) && !s.active());

  // The scan does not even start.
  s.begin();
  s.started(false, 0);
  CHECK(!s.shouldStart(999) && s.shouldStart(1000));
  s.started(false, 1000);
  s.started(false, 2000);
  CHECK(!s.active());

  s.begin();
  s.stop();
  CHECK(!s.active() && !s.shouldStart(0));
}

static void testPortalAddress() {
  CHECK(portal::ipToString(portal::kApIp) == "4.3.2.1");
  const uint8_t ip[4] = {192, 168, 4, 1};
  CHECK(portal::ipToString(ip) == "192.168.4.1");
  CHECK(portal::portalUrl("4.3.2.1") == "http://4.3.2.1/");
  // The AP address must not be in a private range (10/8, 172.16/12, 192.168/16).
  CHECK(portal::kApIp[0] != 10);
  CHECK(!(portal::kApIp[0] == 172 && portal::kApIp[1] >= 16 && portal::kApIp[1] <= 31));
  CHECK(!(portal::kApIp[0] == 192 && portal::kApIp[1] == 168));
}

static void testPortalProbePaths() {
  CHECK(portal::isProbePath("/generate_204"));
  CHECK(portal::isProbePath("/gen_204"));
  CHECK(portal::isProbePath("/hotspot-detect.html"));
  CHECK(portal::isProbePath("/connecttest.txt"));
  CHECK(portal::isProbePath("/ncsi.txt"));
  CHECK(portal::isProbePath("/canonical.html"));
  CHECK(portal::isProbePath("/success.txt"));
  CHECK(!portal::isProbePath("/"));
  CHECK(!portal::isProbePath("/save"));
  CHECK(!portal::isProbePath("/generate_204/x"));
}

void runSetupTests() {
  testGeocoder();
  testPortalApName();
  testPortalQrPayload();
  testPortalPassword();
  testPortalCleanScan();
  testPostcode();
  testPortalValidate();
  testPortalPageEscapes();
  testPortalPageKeepsInput();
  testPortalPageNetworks();
  testPortalScan();
  testPortalAddress();
  testPortalProbePaths();
}
