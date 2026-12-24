#include "geocoder.h"

#include "data/https_get.h"

geocoder::Result geocodePostcode(const String& postcode, float& lat, float& lon) {
  std::string path = geocoder::requestPath(postcode.c_str());
  if (path.empty()) return geocoder::Result::NotFound;

  HttpsGet request(16 * 1024);  // The answer is well under 2 kB
  const int code = request.get(geocoder::kHost, path.c_str());
  if (code != HTTP_CODE_OK) {
    Serial.printf("Geocoder: HTTP %d after %lu ms\n", code, (unsigned long)request.elapsedMs());
    return geocoder::Result::BadResponse;
  }
  return geocoder::parseResponse(request.body(), lat, lon);
}
