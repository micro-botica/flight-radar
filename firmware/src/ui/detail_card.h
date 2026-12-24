#pragma once

#include <lvgl.h>

#include "model/aircraft.h"

// Detail card (issue #20, docs/design/schermen/detail.png): a tap on an
// aircraft on the radar or a row in the list opens it. It shows the
// callsign, airline, type and registration, four tiles (altitude with
// climbing or descending, speed in km/h and knots, distance with the compass
// direction, and the direction it flies), an arc along the top edge in the
// altitude color, arrows to page to the previous or next aircraft with
// "x van y", and an X that closes it. Swiping left or right also pages.
//
// The card lies over the whole screen, above the page dots and below the
// status screens. It follows the chosen aircraft by its ICAO address as new
// data arrives, and closes by itself when that aircraft is gone (also when old
// aircraft are taken off the radar because no new data comes in).

// Builds the card inside `parent` (lv_layer_top()), hidden. Called once by
// navInit().
void detailCardCreate(lv_obj_t* parent);

// Opens the card on `aircraft`. Meant as the select callback of the radar
// and the list.
void detailCardOpen(const Aircraft& aircraft);

void detailCardClose();

bool detailCardIsOpen();

// New aircraft list, sorted nearest first, as for the list screen. The card
// pages through the aircraft the radar shows at `rangeKm`. Cheap to call
// often: only texts that changed are redrawn. Safe to call before
// detailCardCreate().
void detailCardSetAircraft(const Aircraft* list, int count, int rangeKm);

// No new data for a while: the arc, icon, callsign and trend in Gedempt, like
// the aircraft on the radar (radarSetStale()). Cheap to call every loop.
void detailCardSetStale(bool stale);
