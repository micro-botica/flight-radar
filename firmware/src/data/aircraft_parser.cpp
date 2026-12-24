#include "aircraft_parser.h"

#include <ArduinoJson.h>
#include <ctype.h>
#include <math.h>
#include <string.h>

#include <initializer_list>

namespace aircraftparser {
namespace {

// Only these fields are kept from each aircraft. The answer has about 50
// fields per aircraft; filtering keeps the parsed document small.
const char* const kFields[] = {
    "hex", "flight", "r", "t", "desc", "ownOp", "alt_baro", "baro_rate", "geom_rate",
    "gs", "track", "true_heading", "lat", "lon",
};

// Copies `text` into `out` (size bytes), without leading and trailing spaces
// and cut off to fit. With `upper` letters become capitals. Empty when
// `text` is null.
void copyText(const char* text, char* out, size_t size, bool upper = false) {
  out[0] = '\0';
  if (text == nullptr || size == 0) return;
  while (*text == ' ') text++;
  size_t n = strlen(text);
  while (n > 0 && text[n - 1] == ' ') n--;
  if (n > size - 1) n = size - 1;
  for (size_t i = 0; i < n; i++) {
    const char c = text[i];
    out[i] = upper ? static_cast<char>(toupper(static_cast<unsigned char>(c))) : c;
  }
  out[n] = '\0';
}

// The data source writes type names in capitals ("BOEING 737-800"). Words
// of only letters and longer than three get a capital and small letters
// ("Boeing 737-800"); short words and codes such as "ERJ-190" stay as they
// are, because those are usually abbreviations.
void titleCase(char* text) {
  char* word = text;
  while (*word != '\0') {
    while (*word == ' ') word++;
    char* end = word;
    bool letters = true;
    while (*end != '\0' && *end != ' ') {
      if (!isalpha(static_cast<unsigned char>(*end))) letters = false;
      end++;
    }
    if (letters && end - word > 3) {
      for (char* c = word + 1; c < end; c++) {
        *c = static_cast<char>(tolower(static_cast<unsigned char>(*c)));
      }
    }
    word = end;
  }
}

// Type name from "desc" in at most size - 1 characters: without a part in
// brackets ("EMBRAER ERJ-170-200 (long wing)"), cut at a space when it is
// too long, and in title case.
void copyTypeName(const char* desc, char* out, size_t size) {
  char text[48];
  copyText(desc, text, sizeof(text));
  char* bracket = strchr(text, '(');
  if (bracket != nullptr) *bracket = '\0';
  size_t n = strlen(text);
  if (n > size - 1) {
    n = size - 1;
    size_t space = n;
    while (space > 0 && text[space] != ' ') space--;
    if (space > 0) n = space;
    text[n] = '\0';
  }
  copyText(text, out, size);  // Also drops spaces left at the end
  titleCase(out);
}

int32_t clampInt(float value, int32_t low, int32_t high) {
  if (!(value == value)) return 0;  // NaN
  const float rounded = roundf(value);
  if (rounded < static_cast<float>(low)) return low;
  if (rounded > static_cast<float>(high)) return high;
  return static_cast<int32_t>(rounded);
}

// Reads a number field, or returns false when it is missing or not a number.
bool readNumber(JsonObjectConst obj, const char* key, float& value) {
  JsonVariantConst v = obj[key];
  if (!v.is<float>()) return false;
  value = v.as<float>();
  return true;
}

void fill(JsonObjectConst src, float profileLat, float profileLon, Aircraft& a) {
  memset(&a, 0, sizeof(a));

  // Non-ICAO addresses (TIS-B, anonymous) start with '~'.
  const char* hex = src["hex"].as<const char*>();
  if (hex != nullptr && hex[0] == '~') hex++;
  copyText(hex, a.icao, sizeof(a.icao), true);
  copyText(src["flight"].as<const char*>(), a.callsign, sizeof(a.callsign));
  copyText(src["r"].as<const char*>(), a.registration, sizeof(a.registration));
  copyText(src["t"].as<const char*>(), a.type, sizeof(a.type));
  copyTypeName(src["desc"].as<const char*>(), a.typeName, sizeof(a.typeName));
  copyText(src["ownOp"].as<const char*>(), a.airline, sizeof(a.airline));

  float lat = 0.0f, lon = 0.0f;
  a.hasPosition = readNumber(src, "lat", lat) && readNumber(src, "lon", lon);
  if (a.hasPosition) {
    a.lat = lat;
    a.lon = lon;
  }

  // alt_baro is a number in feet, or the text "ground".
  float value = 0.0f;
  JsonVariantConst alt = src["alt_baro"];
  if (alt.is<const char*>()) {
    a.onGround = strcmp(alt.as<const char*>(), "ground") == 0;
  } else if (readNumber(src, "alt_baro", value)) {
    a.altitudeFt = clampInt(value, -2000, 100000);
  }

  if (readNumber(src, "baro_rate", value) || readNumber(src, "geom_rate", value)) {
    a.verticalRateFpm = static_cast<int16_t>(clampInt(value, INT16_MIN, INT16_MAX));
  }
  if (readNumber(src, "gs", value)) {
    a.groundSpeedKt = static_cast<int16_t>(clampInt(value, 0, INT16_MAX));
  }
  // Without a track over the ground, the nose direction is the best guess.
  if (readNumber(src, "track", value) || readNumber(src, "true_heading", value)) {
    a.trackDeg = static_cast<int16_t>(((clampInt(value, -720, 720) % 360) + 360) % 360);
  }

  aircraftDerive(a, profileLat, profileLon);
}

// Sort key: nearest first, aircraft without a position last.
float sortDistance(const Aircraft& a) { return a.hasPosition ? a.distanceKm : INFINITY; }

// Adds `a` to the list. When the list is full, it replaces the farthest
// aircraft if `a` is nearer.
void keepNearest(const Aircraft& a, AircraftList& out) {
  if (out.count < kMaxAircraft) {
    out.items[out.count++] = a;
    return;
  }
  size_t farthest = 0;
  for (size_t i = 1; i < out.count; i++) {
    if (sortDistance(out.items[i]) > sortDistance(out.items[farthest])) farthest = i;
  }
  if (sortDistance(a) < sortDistance(out.items[farthest])) out.items[farthest] = a;
}

// Insertion sort: at most kMaxAircraft items, no extra memory.
void sortByDistance(AircraftList& out) {
  for (size_t i = 1; i < out.count; i++) {
    const Aircraft item = out.items[i];
    size_t j = i;
    while (j > 0 && sortDistance(out.items[j - 1]) > sortDistance(item)) {
      out.items[j] = out.items[j - 1];
      j--;
    }
    out.items[j] = item;
  }
}

}  // namespace

Result parse(const char* json, size_t length, float profileLat, float profileLon,
             AircraftList& out) {
  out.count = 0;
  out.total = 0;

  // The documents live on the heap only inside this function and are freed
  // when it returns, also on errors.
  JsonDocument filter;
  for (const char* list : {"ac", "aircraft"}) {
    JsonObject fields = filter[list].add<JsonObject>();
    for (const char* field : kFields) fields[field] = true;
  }

  JsonDocument doc;
  const DeserializationError error =
      deserializeJson(doc, json, length, DeserializationOption::Filter(filter));
  if (error) return Result::BadJson;

  JsonArrayConst list = doc["ac"].as<JsonArrayConst>();
  if (list.isNull()) list = doc["aircraft"].as<JsonArrayConst>();
  if (list.isNull()) return Result::NoList;

  Aircraft a;
  for (JsonObjectConst src : list) {
    if (src.isNull()) continue;
    fill(src, profileLat, profileLon, a);
    out.total++;
    keepNearest(a, out);
  }
  sortByDistance(out);
  return Result::Ok;
}

}  // namespace aircraftparser
