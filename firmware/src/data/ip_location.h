#pragma once

#include "data/ip_location_core.h"

// Asks FreeIPAPI where the public IP address of this network is (issue #71).
// Needs a Wi-Fi connection. Blocks until the answer is in, at most
// fetchbudget::kAttemptMs (8 s), so it runs in the background task
// (BackgroundFetcher), when iplocation::Locator::shouldFetch() says so.
// Returns false when there is no usable answer.
bool fetchIpLocation(float& lat, float& lon);
