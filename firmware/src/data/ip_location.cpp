#include "ip_location.h"

#include "data/https_get.h"

bool fetchIpLocation(float& lat, float& lon) {
  HttpsGet request(16 * 1024);  // The answer is well under 2 kB
  const int code = request.get(iplocation::kHost, iplocation::kPath);
  if (code != HTTP_CODE_OK) {
    Serial.printf("IP location: HTTP %d after %lu ms\n", code, (unsigned long)request.elapsedMs());
    return false;
  }
  const bool ok = iplocation::parseResponse(request.body(), lat, lon);
  if (!ok) Serial.println("IP location: unusable answer");
  return ok;
}
