// "Geen gegevens" (7g, issue #14): the reason, the second line, the countdown,
// the button, and when aircraft without new data turn grey and go.
#include <string.h>

#include "../src/data/aircraft_fetch_core.h"
#include "../src/ui/radar_no_data_logic.h"
#include "test_check.h"

using fetchhealth::State;

static void testNoDataReason() {
  puts("no data: reason per fetch state");
  CHECK(radarNoDataReason(State::NoInternet) == RadarNoDataReason::NoInternet);
  CHECK(radarNoDataReason(State::NoNetwork) == RadarNoDataReason::NoInternet);
  CHECK(radarNoDataReason(State::Unreachable) == RadarNoDataReason::NoAnswer);
  // Style guide v6: an error code or an unreadable answer is "Geen antwoord".
  CHECK(radarNoDataReason(State::ServerError) == RadarNoDataReason::NoAnswer);
  CHECK(radarNoDataReason(State::BadData) == RadarNoDataReason::NoAnswer);
  // HTTP 429 is "Te druk".
  CHECK(radarNoDataReason(State::RateLimited) == RadarNoDataReason::Busy);
  CHECK(strcmp(radarNoDataReasonText(RadarNoDataReason::NoInternet), "Geen internet") == 0);
  CHECK(strcmp(radarNoDataReasonText(RadarNoDataReason::NoAnswer), "Geen antwoord") == 0);
  CHECK(strcmp(radarNoDataReasonText(RadarNoDataReason::Busy), "Te druk") == 0);
}

static void testNoDataFailing() {
  puts("no data: failing after a failed attempt or 8 s without an answer");
  CHECK(!radarFetchFailing(State::Idle, 0));
  CHECK(!radarFetchFailing(State::Ok, 0));
  CHECK(radarFetchFailing(State::Unreachable, 0));
  CHECK(radarFetchFailing(State::RateLimited, 0));
  // An attempt that cannot be cut short: 7g after 8 s anyway.
  CHECK(!radarFetchFailing(State::Ok, 7999));
  CHECK(radarFetchFailing(State::Ok, 8000));
  CHECK(radarFetchFailing(State::Idle, 8000));  // The very first attempt
}

static void testNoDataStartup() {
  puts("no data: the first attempt after Wi-Fi connects is not a failure");
  aircraftfetch::Schedule schedule;
  RadarFetchStatus f;
  f.state = schedule.reconnected(1000);  // Was NoNetwork while connecting
  f.attempting = true;
  f.fetchingForMs = 1200;
  CHECK(!radarNoDataView(f).failing);  // "Vliegtuigen zoeken" shows
  f.fetchingForMs = 8000;
  CHECK(radarNoDataView(f).failing);
}

static void testNoDataCountdown() {
  puts("no data: countdown per second under 1 min, whole minutes rounded up from 1 min");
  char text[16];
  radarRetryInText(30000, text, sizeof(text));
  CHECK(strcmp(text, "30 s") == 0);
  radarRetryInText(29001, text, sizeof(text));
  CHECK(strcmp(text, "30 s") == 0);
  radarRetryInText(29000, text, sizeof(text));
  CHECK(strcmp(text, "29 s") == 0);
  radarRetryInText(1, text, sizeof(text));
  CHECK(strcmp(text, "1 s") == 0);
  radarRetryInText(59000, text, sizeof(text));
  CHECK(strcmp(text, "59 s") == 0);
  radarRetryInText(59001, text, sizeof(text));
  CHECK(strcmp(text, "1 min") == 0);
  radarRetryInText(60000, text, sizeof(text));
  CHECK(strcmp(text, "1 min") == 0);
  radarRetryInText(60001, text, sizeof(text));
  CHECK(strcmp(text, "2 min") == 0);
  radarRetryInText(120000, text, sizeof(text));
  CHECK(strcmp(text, "2 min") == 0);
  radarRetryInText(0, text, 0);  // No room: nothing written, no crash
}

static RadarNoDataView view(State state, bool attempting, uint32_t fetchingForMs,
                            uint32_t retryInMs) {
  RadarFetchStatus f;
  f.state = state;
  f.attempting = attempting;
  f.fetchingForMs = fetchingForMs;
  f.retryInMs = retryInMs;
  return radarNoDataView(f);
}

static void testNoDataView() {
  puts("no data: line and button of 7g");
  RadarNoDataView v = view(State::Ok, false, 0, 10000);
  CHECK(!v.failing);
  CHECK(v.line[0] == '\0');
  CHECK(v.button == RadarNoticeButton::None);

  // The three reasons of the style guide, with the countdown.
  v = view(State::NoInternet, false, 0, 30000);
  CHECK(v.failing);
  CHECK(strcmp(v.line, "Geen internet, opnieuw over 30 s") == 0);
  CHECK(v.button == RadarNoticeButton::Enabled);
  v = view(State::Unreachable, false, 0, 120000);
  CHECK(strcmp(v.line, "Geen antwoord, opnieuw over 2 min") == 0);
  CHECK(v.button == RadarNoticeButton::Enabled);
  v = view(State::ServerError, false, 0, 10000);
  CHECK(strcmp(v.line, "Geen antwoord, opnieuw over 10 s") == 0);
  v = view(State::BadData, false, 0, 60000);
  CHECK(strcmp(v.line, "Geen antwoord, opnieuw over 1 min") == 0);
  v = view(State::RateLimited, false, 0, 120000);
  CHECK(strcmp(v.line, "Te druk, opnieuw over 2 min") == 0);
  CHECK(v.button == RadarNoticeButton::None);  // Asking again makes it worse

  // During an attempt: "Bezig met nieuwe poging", "Opnieuw" disabled.
  v = view(State::Unreachable, true, 0, 0);
  CHECK(strcmp(v.line, "Bezig met nieuwe poging") == 0);
  CHECK(v.button == RadarNoticeButton::Disabled);
  v = view(State::NoInternet, false, 1500, 0);
  CHECK(strcmp(v.line, "Bezig met nieuwe poging") == 0);
  CHECK(v.button == RadarNoticeButton::Disabled);
  // No wait left, the attempt is about to start.
  v = view(State::Unreachable, false, 0, 0);
  CHECK(strcmp(v.line, "Bezig met nieuwe poging") == 0);
  // "Te druk" keeps no button, also during an attempt.
  v = view(State::RateLimited, true, 500, 0);
  CHECK(v.button == RadarNoticeButton::None);

  // 8 s without an answer while the last attempt went well: 7g, still busy.
  v = view(State::Ok, true, 8000, 0);
  CHECK(v.failing);
  CHECK(v.reason == RadarNoDataReason::NoAnswer);
  CHECK(strcmp(v.line, "Bezig met nieuwe poging") == 0);
  CHECK(v.button == RadarNoticeButton::Disabled);

  // Every line fits the buffer, also the longest.
  v = view(State::Unreachable, false, 0, 59000);
  CHECK(strcmp(v.line, "Geen antwoord, opnieuw over 59 s") == 0);
}

static void testNoDataCountdownFollowsRetries() {
  puts("no data: countdown follows the retries 10 s, 30 s, 60 s, 2 min");
  aircraftfetch::Schedule s;
  uint32_t t = 0;
  const char* want[] = {"Geen antwoord, opnieuw over 10 s", "Geen antwoord, opnieuw over 30 s",
                        "Geen antwoord, opnieuw over 1 min", "Geen antwoord, opnieuw over 2 min",
                        "Geen antwoord, opnieuw over 2 min"};
  for (const char* line : want) {
    s.fetched(t, 52.4f, 4.8f, 40, State::Unreachable, 0, 0);
    const RadarNoDataView v = view(State::Unreachable, false, 0, s.retryInMs(t));
    CHECK(strcmp(v.line, line) == 0);
    t += s.waitMs();
  }
  // Half way through 2 min: one minute and a bit left is "2 min", then "1 min",
  // then per second.
  s.fetched(t, 52.4f, 4.8f, 40, State::Unreachable, 0, 0);
  CHECK(strcmp(view(State::Unreachable, false, 0, s.retryInMs(t + 30000)).line,
               "Geen antwoord, opnieuw over 2 min") == 0);
  CHECK(strcmp(view(State::Unreachable, false, 0, s.retryInMs(t + 60000)).line,
               "Geen antwoord, opnieuw over 1 min") == 0);
  CHECK(strcmp(view(State::Unreachable, false, 0, s.retryInMs(t + 61000)).line,
               "Geen antwoord, opnieuw over 59 s") == 0);
  // After a success it starts at 10 s again.
  s.fetched(t + 120000, 52.4f, 4.8f, 40, State::Ok, 0, 0);
  s.fetched(t + 130000, 52.4f, 4.8f, 40, State::NoInternet, 0, 0);
  CHECK(strcmp(view(State::NoInternet, false, 0, s.retryInMs(t + 130000)).line,
               "Geen internet, opnieuw over 10 s") == 0);
}

static void testAircraftAge() {
  puts("no data: aircraft grey after 30 s, gone after 60 s");
  const uint32_t every10s = aircraftfetch::kIntervalMs;
  CHECK(radarAircraftAge(true, 0, every10s) == RadarAircraftAge::Fresh);
  CHECK(radarAircraftAge(true, 29999, every10s) == RadarAircraftAge::Fresh);
  CHECK(radarAircraftAge(true, 30000, every10s) == RadarAircraftAge::Grey);
  CHECK(radarAircraftAge(true, 59999, every10s) == RadarAircraftAge::Grey);
  CHECK(radarAircraftAge(true, 60000, every10s) == RadarAircraftAge::Gone);
  CHECK(radarAircraftAge(false, 600000, every10s) == RadarAircraftAge::Fresh);  // Nothing shown
  // Up to once per 15 s the limits stay; less often they are 2 and 4 times
  // the interval.
  CHECK(radarGreyAfterMs(15000) == 30000);
  CHECK(radarGoneAfterMs(15000) == 60000);
  CHECK(radarGreyAfterMs(20000) == 40000);
  CHECK(radarGoneAfterMs(20000) == 80000);
  CHECK(radarAircraftAge(true, 39999, 20000) == RadarAircraftAge::Fresh);
  CHECK(radarAircraftAge(true, 40000, 20000) == RadarAircraftAge::Grey);
  CHECK(radarAircraftAge(true, 80000, 20000) == RadarAircraftAge::Gone);
}

static void testNoDataNotice() {
  puts("no data: 7g only when no aircraft are left, and before 7f");
  CHECK(!radarShowsNoData(true, 3));  // Aircraft still shown (fresh or grey)
  CHECK(radarShowsNoData(true, 0));
  CHECK(!radarShowsNoData(false, 0));
  RadarNoticeWants w = {true, true, true, true};
  CHECK(radarChooseNotice(w) == RadarNotice::NoData);  // During an attempt it stays 7g
}

void runNoDataTests() {
  testNoDataReason();
  testNoDataFailing();
  testNoDataStartup();
  testNoDataCountdown();
  testNoDataView();
  testNoDataCountdownFollowsRetries();
  testAircraftAge();
  testNoDataNotice();
}
