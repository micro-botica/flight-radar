#pragma once

#include <Arduino.h>

#include "data/geocoder_core.h"

// Turns a Dutch postcode ("1234 AB") into latitude and longitude with the
// PDOK Locatieserver. Needs a Wi-Fi connection. Blocks until the answer is
// in, at most fetchbudget::kAttemptMs (8 s), so it runs in the background
// task (BackgroundFetcher). The profile web page still calls it directly
// when a profile is saved, because the form needs the answer.
geocoder::Result geocodePostcode(const String& postcode, float& lat, float& lon);
