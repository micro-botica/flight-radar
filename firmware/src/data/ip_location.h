#pragma once

#include "data/ip_location_core.h"

// Asks FreeIPAPI where the public IP address of this network is (issue #71).
// Needs a Wi-Fi connection. Blocks for up to a few seconds, so only call it
// when iplocation::Locator::shouldFetch() says so (once per connection).
// Returns false when there is no usable answer.
bool fetchIpLocation(float& lat, float& lon);
