#pragma once

#include <string>

#include "status_logic.h"

// Status screens on the status layer of the navigation (navStatusLayer()):
// first-time setup (QR code), "Verbinden met wifi", "Geen wifi" and "Nieuwe
// versie installeren" (#25). Call
// statusScreenUpdate() every loop with the view from StatusTracker; it builds
// the screen when the kind changes, updates the texts, and shows or hides the
// layer. Call navInit() first.

// Called when the user taps "Opnieuw" or "Instellen" on "Geen wifi".
void statusScreenOnRetry(void (*callback)());
void statusScreenOnSetup(void (*callback)());

// apName is the network name of the setup portal, password its Wi-Fi
// password and address the address of its setup page (e.g. "4.3.2.1"), all
// used by StatusKind::Setup.
void statusScreenUpdate(const StatusView& view, const std::string& apName,
                        const std::string& password, const std::string& address);
