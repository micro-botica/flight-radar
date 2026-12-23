#include "ip_location.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

bool fetchIpLocation(float& lat, float& lon) {
  // Nothing secret is sent and the answer is only an estimate, so the
  // certificate is not pinned (no CA bundle to maintain on the device).
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  String url = String("https://") + iplocation::kHost + iplocation::kPath;
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  bool ok = false;
  if (code == HTTP_CODE_OK) {
    String body = http.getString();
    ok = iplocation::parseResponse(body.c_str(), lat, lon);
    if (!ok) Serial.println("IP location: unusable answer");
  } else {
    Serial.printf("IP location: HTTP %d\n", code);
  }
  http.end();
  return ok;
}
