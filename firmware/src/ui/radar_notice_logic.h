#pragma once

// Pure rules for the notices on the radar (style guide v6, "Meldingen op de
// radar"): which notice shows when, the texts, the timing that keeps "Vliegtuigen
// zoeken" from flashing, and the steps of its little aircraft. Free of LVGL so
// it can be tested on a PC.
//
// The notices share one place under the home point and never show together:
//   7g "Geen gegevens"              fetching fails and no aircraft are left (#14)
//   7f "Vliegtuigen zoeken"         no data yet for this place and range (#174)
//   7e card "Postcode niet gevonden" (and the other "Locatie geschat" reasons, #71)
//   7d "Geen vliegtuigen in bereik" data arrived, nothing in range (#82)

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// The button of a notice.
enum class RadarNoticeButton : uint8_t {
  None,
  Enabled,
  Disabled,  // Shown but not tappable, text in the disabled color (7g during a retry)
};

// In order of priority: the first one that applies shows.
enum class RadarNotice : uint8_t {
  None,
  NoData,        // 7g
  Searching,     // 7f
  LocationCard,  // The "Locatie geschat" card of 7e
  NoAircraft,    // 7d
};

// What each notice would like to do right now; radarChooseNotice() picks one.
struct RadarNoticeWants {
  bool noData;        // 7g: radarShowsNoData()
  bool searching;     // 7f: RadarSearch::shown()
  bool locationCard;  // 7e card: radarShowsLocationNotice()
  bool noAircraft;    // 7d: radarShowsNoAircraft()
};

constexpr RadarNotice radarChooseNotice(const RadarNoticeWants& w) {
  return w.noData         ? RadarNotice::NoData
         : w.searching    ? RadarNotice::Searching
         : w.locationCard ? RadarNotice::LocationCard
         : w.noAircraft   ? RadarNotice::NoAircraft
                          : RadarNotice::None;
}

// 7g: fetching fails (`failing`, set by the fetch code through
// radarSetNoData()) and there are no aircraft (left) on the radar. While
// aircraft are still shown, the radar keeps them and shows no notice.
constexpr bool radarShowsNoData(bool failing, int shownCount) {
  return failing && shownCount == 0;
}

// 7f timing. The radar waits kRadarSearchDelayMs before "Vliegtuigen zoeken"
// appears, so it does not flash when the data comes almost at once. Once it
// shows, it stays at least kRadarSearchMinMs; aircraft that arrive meanwhile
// wait until then. After kRadarSearchSlowMs without data the second line says
// it takes longer than normal.
constexpr uint32_t kRadarSearchDelayMs = 800;
constexpr uint32_t kRadarSearchMinMs = 1000;
constexpr uint32_t kRadarSearchSlowMs = 4000;  // Style guide v6 (was 8 s)

// The second line of 7f.
enum class RadarSearchLine : uint8_t {
  Postcode,  // "Postcode opzoeken"
  Range,     // "Binnen 40 km"
  Slow,      // "Dit duurt langer dan normaal"
};

// Keeps track of "Vliegtuigen zoeken". Call update() on every radar update
// and regularly in between (the radar does it every animation step), with:
//   hasData     a list arrived for the current place and range
//   shownCount  aircraft placed on the radar from the current list
// The radar is "waiting" while it has no data and shows no aircraft. That
// also covers a new place or range: the old aircraft go at once, so waiting
// starts again.
class RadarSearch {
 public:
  void update(bool hasData, int shownCount, uint32_t nowMs) {
    const bool waiting = !hasData && shownCount == 0;
    if (waiting) {
      if (!waiting_) {
        waiting_ = true;
        sinceMs_ = nowMs;
      }
      if (!shown_ && nowMs - sinceMs_ >= kRadarSearchDelayMs) {
        shown_ = true;
        shownAtMs_ = nowMs;
      }
    } else {
      waiting_ = false;
      if (shown_ && nowMs - shownAtMs_ >= kRadarSearchMinMs) shown_ = false;
    }
  }

  // "Vliegtuigen zoeken" shows.
  bool shown() const { return shown_; }

  // Data arrived while "Vliegtuigen zoeken" still has to stay: the radar keeps
  // the aircraft and the count hidden until it goes.
  bool holding() const { return shown_ && !waiting_; }

  // The second line: the postcode while it is being looked up, then the
  // range, and after kRadarSearchSlowMs of waiting that it takes longer.
  RadarSearchLine line(bool lookingUpPostcode, uint32_t nowMs) const {
    if (lookingUpPostcode) return RadarSearchLine::Postcode;
    return waiting_ && nowMs - sinceMs_ >= kRadarSearchSlowMs ? RadarSearchLine::Slow
                                                              : RadarSearchLine::Range;
  }

 private:
  bool waiting_ = false;
  bool shown_ = false;
  uint32_t sinceMs_ = 0;
  uint32_t shownAtMs_ = 0;
};

// Whether the count top left shows a number. Unknown before the first data
// for this place and range, while "Vliegtuigen zoeken" holds the aircraft back
// and during "Geen gegevens": then only the grey icon shows. Aircraft still on
// the radar while fetching fails are counted.
constexpr bool radarCountKnown(bool hasData, int shownCount, bool holding, bool noData) {
  return (hasData || shownCount > 0) && !holding && !noData;
}

// Texts (style guide, "Teksten").
constexpr const char* kRadarNoAircraftTitle = "Geen vliegtuigen in bereik";
constexpr const char* kRadarNoAircraftButton = "Bereik vergroten";
constexpr const char* kRadarSearchTitle = "Vliegtuigen zoeken";
constexpr const char* kRadarNoDataTitle = "Geen gegevens";
constexpr const char* kRadarNoDataButton = "Opnieuw";

inline void radarSearchLineText(RadarSearchLine line, int rangeKm, char* out, size_t size) {
  if (size == 0) return;
  switch (line) {
    case RadarSearchLine::Postcode: snprintf(out, size, "Postcode opzoeken"); break;
    case RadarSearchLine::Slow: snprintf(out, size, "Dit duurt langer dan normaal"); break;
    case RadarSearchLine::Range:
    default: snprintf(out, size, "Binnen %d km", rangeKm); break;
  }
}

// The little aircraft of 7f (style guide, "Animatie van 7f"): 20 positions
// 8 px apart from x = -78 to 74 (relative to the middle of the line), then
// 2 steps away, then again. Day: one step per 125 ms (2.75 s a round), night:
// per 250 ms (5.5 s).
constexpr int kRadarSearchPositions = 20;
constexpr int kRadarSearchStepsPerRound = kRadarSearchPositions + 2;
constexpr int kRadarSearchFirstX = -78;
constexpr int kRadarSearchStepPx = 8;
constexpr uint32_t kRadarSearchStepMsDay = 125;
constexpr uint32_t kRadarSearchStepMsNight = 250;
constexpr int kRadarSearchLineHalf = 78;  // The line is 156 px wide
constexpr int kRadarSearchTailCount = 4;
constexpr int kRadarSearchTailLength = 8;
constexpr int kRadarSearchTailGap = 12;  // From the middle of the aircraft to the first piece

constexpr int radarSearchStep(uint32_t nowMs, bool night) {
  return static_cast<int>((nowMs / (night ? kRadarSearchStepMsNight : kRadarSearchStepMsDay)) %
                          kRadarSearchStepsPerRound);
}

// Whether the aircraft shows at this step, and where (middle, x relative to
// the middle of the line).
constexpr bool radarSearchPlaneVisible(int step) {
  return step >= 0 && step < kRadarSearchPositions;
}
constexpr int radarSearchPlaneX(int step) { return kRadarSearchFirstX + step * kRadarSearchStepPx; }

// Tail piece `i` (0 is the one right behind the aircraft): its left x, 8 px
// long, ending kRadarSearchTailGap + 8 * i px left of the aircraft's middle.
constexpr int radarSearchTailLeft(int planeX, int i) {
  return planeX - kRadarSearchTailGap - (i + 1) * kRadarSearchTailLength;
}

// Pieces that stick out of the line on the left are left out.
constexpr bool radarSearchTailVisible(int planeX, int i) {
  return radarSearchTailLeft(planeX, i) >= -kRadarSearchLineHalf;
}
