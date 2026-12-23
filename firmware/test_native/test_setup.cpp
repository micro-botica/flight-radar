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

static void testPortalPostcode() {
  CHECK(portal::normalizePostcode("1234ab") == "1234 AB");
  CHECK(portal::normalizePostcode(" 1234 AB ") == "1234 AB");
  CHECK(portal::normalizePostcode("0123 AB").empty());
  CHECK(portal::normalizePostcode("12345").empty());
  CHECK(portal::normalizePostcode("1234 A1").empty());
}

static void testPortalValidate() {
  SetupResult out;
  CHECK(portal::validate({"Net", "password1", "1234ab", ""}, out).empty());
  CHECK(out.postcode == "1234 AB" && out.profileName == "Home");
  CHECK(portal::validate({"", "", "1234 AB", "x"}, out) != "");
  CHECK(portal::validate({"Net", "short", "1234 AB", "x"}, out) != "");
  CHECK(portal::validate({"Net", "", "1234 AB", "x"}, out).empty());  // open
  CHECK(portal::validate({"Net", "", "nope", "x"}, out) != "");
}

static void testPortalPageEscapes() {
  std::string page = portal::setupPage({{"<b>\"x", -50}}, "");
  CHECK(page.find("<b>\"x") == std::string::npos);
  CHECK(page.find("&lt;b&gt;&quot;x") != std::string::npos);
  CHECK(portal::donePage("A&B").find("A&amp;B") != std::string::npos);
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
  testPortalPostcode();
  testPortalValidate();
  testPortalPageEscapes();
  testPortalAddress();
  testPortalProbePaths();
}
