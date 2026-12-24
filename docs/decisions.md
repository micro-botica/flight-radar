# Decisions

## 1. ADS-B data source

Status: accepted (issue #1), updated 7 December 2026

### Context

The radar needs live aircraft positions around the device. We refresh every 5 to 10 seconds and show position, altitude, heading, callsign, aircraft type and registration.

### Options compared

| | airplanes.live | adsb.lol | OpenSky |
|---|---|---|---|
| Rate limit | 1 request per second | Not published, dynamic based on load | Daily credits: 400 anonymous, 4,000 registered, 8,000 active feeder |
| API key | No | No (may become required for feeders later) | No when anonymous, account for more credits |
| Terms | Non-commercial, no SLA | Data under ODbL, commercial use unclear | Research and non-commercial |
| Query by location | Point and radius (`/v2/point/lat/lon/nm`) | Point and radius in nautical miles, up to about 250 nm | Bounding box only (`/states/all`) |
| Freshness | Real time | Real time | 10 s anonymous, 5 s logged in |
| Fields | readsb style JSON: hex, callsign, position, altitude, speed, track, vertical rate, squawk, type, registration | Same readsb style JSON | icao24, callsign, position, altitudes, speed, track, vertical rate, squawk, country. No type or registration, many fields can be `null` |

### Decision

Updated on 23 December 2026: the board now uses **adsb.fi** (issue #182). adsb.lol allows 500 requests a day per IP without a key (response header `x-ratelimit-limit: 500, 500;w=86400`), so a fetch every 10 s runs out after about 83 minutes. A free adsb.lol key gives 1,000 a day, still too few. adsb.fi has no daily limit, only 1 request a second, and the same readsb fields. It is non-commercial only, which fits a gift; selling needs another choice (issue #73). The browser preview still uses adsb.lol data, because GitHub Actions fetches it every 10 minutes from its own IP.

Updated on 7 December 2026: airplanes.live now answers every API request with HTTP 403 and a link to paid plans (from $25 per month, no commercial use). adsb.lol and adsb.fi both still answer without a key.

1. **Primary: adsb.fi** (`https://opendata.adsb.fi/api/v2/lat/{lat}/lon/{lon}/dist/{nm}`, up to 250 nm). Free, no key, at most 1 request a second, non-commercial use only. Readsb style JSON, the list is called `aircraft`, and it adds `desc` (full aircraft type name). The parser also accepts the adsb.lol list name `ac`.
2. **adsb.lol is no longer used by the board.** Free and no key, but only 500 requests a day per IP. It is only used for the browser preview data. There is no automatic fallback to adsb.lol in the client.
3. **airplanes.live is no longer used.** Its API now needs a paid plan. The JSON format is the same, so a paid plan could be added later without a new parser.
4. **OpenSky is not used** for the live view. The credit limits do not allow a 5 to 10 second refresh, and it lacks aircraft type and registration.

### Consequences

- The firmware needs one parser for the readsb style JSON format (issue #12).
- adsb.lol calls its v2 queries "metered" and may require a key in the future. The client must handle errors, back off, and show a clear status when the source is unavailable (issue #14).
- We need only 1 request per 5 to 10 seconds per device. The browser preview uses separate data fetched every 10 minutes by GitHub Actions (`.github/workflows/live-data.yml`), so it adds 12 requests per hour in total.
- The ADS-B services block requests from other websites (no CORS header), so the browser preview cannot call them directly. It reads the files on the `live-data` branch instead.

### To verify

- adsb.lol and adsb.fi terms of use and whether a key becomes required, before giving the device away or selling it (issue #73). adsb.fi is non-commercial only.
- adsb.lol data is under the ODbL; mention the source where data is shown publicly.

## 2. Ownership per side

Status: accepted (issue #3)

### Context

The work splits into a data side and a UI side. We want clear boundaries so we do not get in each other's way, but Maarten and Mick both work on both sides, depending on who has time.

### Decision

1. **No fixed owner per person.** Either of us can take either side.
2. **Claim by assigning.** Whoever starts an issue assigns it to themselves first. An assigned issue is owned by that person until it is merged or released again.
3. **The boundary is the `Aircraft` list.** The data side produces it, the UI side draws it. Changes to the `Aircraft` struct are agreed in the issue or pull request before they are merged.

### Sides for milestones 1 and 2

| Side | Topics | Issues |
|---|---|---|
| Data | Wi-Fi, time (NTP/RTC), ADS-B fetch, JSON parsing, fake data source, error handling, location and postcode, captive portal | #10, #11, #12, #13, #14, #24, #30, #69, #70, #71 |
| UI | Display with LVGL, touch (CST820), UI theme | #6, #7, #76 |
| Shared | PlatformIO project and CI, then shared | #5, #8 |

### Consequences

- Nobody waits for the other to be free. Pick an unassigned issue and assign yourself.
- Assigning the issues of milestones 1 and 2 happens in GitHub, one by one, when someone picks them up.

## 3. UI theme and layout rules

Status: accepted (issue #76), updated for style guide version 2

### Context

All screens must look the same. The values come from `docs/design/stijlgids.md`, now version 2. Version 2 makes the radar smaller, raises the smallest text to 15 px and uses whole pixel line widths, so the design matches what LVGL can draw.

### Decision

1. **One place for the theme.** Colors, fonts and sizes are constants in `firmware/src/ui/theme.h`. Screens use these constants and never hard-code a color, font or size.
2. **Fonts.** Inter (500, 600) and Space Grotesk (500, 600) from Google Fonts (SIL Open Font License), converted to LVGL fonts in `firmware/src/ui/fonts/`. Only the sizes in the font table of the style guide are included:
   - Space Grotesk 600: 116, 96, 46, 26, 22, 20, 18
   - Space Grotesk 500: 20
   - Inter 600: 20, 18, 16, 15
   - Inter 500: 21 (only the date on the clock)
3. **Large fonts are digits only.** The 116 px and 96 px fonts only contain `0-9`, `:`, `°` and `-`.
4. **Smallest text is 15 px, and small text is Inter 600.** Sizes in the design that are not in the table (28, 24, 21, 19, 17) use the nearest size from the table.
5. **Radar size.** The radar stays within a radius of 180 px from the center (240, 240). Rings at 45, 90, 135 and 180 px, which is 4.5 px per km at the 40 km range.
6. **Edge band.** The band between 180 and 240 px is only for the N indicator (top), aircraft count (top left), time (top right) and the page dots (bottom). Keep at least 10 px from the round edge.
7. **Whole pixel lines.** Inner rings 1 px, outer ring and sweep line 2 px. All rings use Line strong (`#2E3B4A`).
8. **At most 4 callsigns on the radar**, for the 4 nearest aircraft (3 in night mode). A label that touches another label or icon is hidden.
9. **No dashed arcs.** LVGL cannot draw a dashed arc, so the design uses solid lines only.
10. **Touch targets.** At least 48 x 48 px. On the radar, a tap that hits several aircraft selects the nearest one.
11. **Ring labels (style guide version 3).** "20", "30" and "40 km" are centered on the north axis, just inside their ring: `lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y)` with y = 240 - radius + 4 (154, 109 and 64). The 10 km ring has no label. Each label has its own box in the background color (`LV_OPA_COVER`, padding 4 px left and right, 1 px top and bottom, radius 4 px), so it stays readable over the sweep and ring lines. At night only "20" and "40 km" are shown, in `#6E7785` on a `#000000` box. On the "location estimated" screen only "20" and "30" are shown, because the warning pill sits where "40 km" is.
12. **Fixed draw order on the radar**, from bottom to top: rings, sweep, ring labels, aircraft, callsigns, edge info (N, north arrow, count, time, page dots). The radar screen has one layer per step (`radarLayer()` in `radar_screen.h`); new parts go into their layer.
13. **Ring labels are obstacles for callsigns.** A callsign may not overlap a visible ring label box (`radarRingLabelAreas()` and `radarCallsignBlocked()`). An aircraft icon may partly cover a ring label.

### Consequences

- A change to a color or size is made once in `theme.h`.
- Adding a font size means regenerating it and declaring it in `theme.h`.
- Version 1 fonts that are no longer used (Space Grotesk 500 17, Inter 600 13, Inter 500 15 and 13) are removed.
- The sweep fan would refresh a large part of the screen if it were redrawn whole. Instead the sweep (issue #18) steps every 40 ms (25 steps per second) and only redraws the bounding box of the slice it passed over: the old fan plus the new one, about 30 degrees, at most about a quarter of the radar. Whether that holds 25 steps per second on the board with 20 or more aircraft has not been measured yet (T02, #102).

## 4. Weather source

Status: decided by Maarten on PR #126: MET Norway. Confirmed when this PR is merged.

### Context

The weather screen (#33) shows the current temperature, weather type, wind direction and force (Beaufort) and the chance of rain, plus an hourly forecast for the next 4 hours (#32). It uses the coordinates of the active location profile. We fetch every 15 minutes, so about 100 requests per day per device. The ESP32 parses the answer, so the size of the JSON response matters.

### Options compared

| | Open-Meteo | MET Norway (Locationforecast 2.0) | OpenWeatherMap (One Call) | Buienradar JSON | KNMI Data Platform |
|---|---|---|---|---|---|
| API key | No | No, but a User-Agent with app name and contact is required | Yes, account with credit card | No | Yes (free key) |
| Free limit | Under 10,000 per day, 5,000 per hour, 600 per minute | No fixed number, fair use with caching | 1,000 per day, calls above that are billed | Not published | Per key, low for anonymous use |
| Commercial use | Paid plan required | Allowed (CC BY 4.0 and NLOD 2.0, credit MET Norway) | Allowed within the plan | Not clear, the related BR Plus terms only allow personal, non-commercial use | Allowed (open data) |
| Coverage | Worldwide, models include KNMI and DWD | Worldwide, best in the Nordic countries | Worldwide | Netherlands only | Netherlands |
| Fields we need | All: temperature, WMO weather code, wind speed and direction, hourly rain chance | Temperature, symbol, wind, rain amount per hour. Rain chance only in the larger `complete` product | All | Current values per station and a daily forecast, no hourly forecast | Forecasts as model files (GRIB, NetCDF), not as simple JSON |
| Response size for our query | 834 bytes (measured) | About 40 KB for `compact` (measured) | Not measured (needs an account) | About 34 KB for the full feed (measured) | Large files |
| Choose fields and hours | Yes (`current`, `hourly`, `forecast_hours`) | No | Partly (`exclude`) | No | No |

### Decision

1. **Use MET Norway Locationforecast 2.0 (`compact`) for the weather screen.** No key, free, worldwide, and the terms allow commercial use, so we do not have to switch when the radar is sold (#73). The price is a bigger response (about 40 KB) and a bit more work in the firmware.
2. **One request per 15 minutes** per device, for the active profile. Respect the cache headers: send `If-Modified-Since` with the `Last-Modified` of the previous answer and do not fetch again before `Expires`. A `304` answer costs almost nothing.
3. **Identify the app.** Every request has a `User-Agent` with the app name and a contact address, for example `FlightRadar/1.0 (contact address)`. The contact address is set in the local configuration and not hard coded in the source.
4. **Credit MET Norway** on the settings or info screen and in the README (CC BY 4.0).
5. **Rain chance is not in `compact`.** The screen shows the expected rain amount in mm for the next hour (`next_1_hours`) and derives the rain icon from the symbol code. Showing a real percentage needs the `complete` product, which is larger. Decide this in #33 when the design is built.

### Request

```
https://api.met.no/weatherapi/locationforecast/2.0/compact?lat=52.37&lon=4.90
```

Coordinates have at most 4 decimals, otherwise the service answers with an error or a redirect. The request needs a `User-Agent` header (see above).

### Reading the answer

- Current values: the first entry of `properties.timeseries`: `air_temperature`, `wind_speed` (m/s, converted to Beaufort on the device) and `wind_from_direction`.
- Weather type: `next_1_hours.summary.symbol_code`, for example `partlycloudy_day`. The suffix `_day`, `_night` or `_polartwilight` tells whether to show a sun or a moon. The symbol codes map onto the four icons of the design (sun, partly cloudy, cloudy, rain).
- Hourly forecast: the next entries of `timeseries`, one per hour for the first day.
- Times are in UTC. The device converts them with the time zone of the clock, so a location profile outside the Netherlands also shows the right local hour.

### Consequences

- The response is about 40 KB, so the firmware must not load it as one string. Parse it as a stream and keep only the few fields we need (for example with an ArduinoJson filter).
- The fetch runs in its own task, not in the UI loop, and the TLS client is freed after each fetch. A TLS handshake needs a lot of heap and blocks for a few seconds. Use the ESP32 certificate bundle for `api.met.no` instead of pinning one root certificate, so a certificate change does not break the screen.
- The firmware needs a table from symbol code to icon and Dutch description.
- The weather source is behind one interface, so switching source later only replaces the fetch and the parser.
- MET Norway has no SLA. The weather screen must show the last known weather with its time when a fetch fails.
- The simulator needs mock weather data in `simulator/main.cpp` for the preview.

### To verify

- The minimum cache times and fair use rules come from the MET Norway documentation and were not fully confirmed on the official pages. Check [api.met.no/doc/TermsOfService](https://api.met.no/doc/TermsOfService) before the first release.
- The memory and time cost of the TLS fetch and the stream parser on the board has not been measured. This belongs to the board test task for the weather screen.
- Whether `next_1_hours` has a usable rain amount for every hour we show has to be checked against a live answer when the parser is written.
- Open-Meteo stays the fallback if the 40 KB answer turns out too heavy for the board. Its terms need a paid plan for sale.

## 5. Error handling for online data

Status: accepted (issue #14)

### Context

The radar, the weather and the postcode lookup depend on free web services. Wi-Fi can drop, a server can be down or slow, and a server can limit the number of requests. adsb.lol without a key allows 500 requests per day per IP and reports that in every answer: `x-ratelimit-limit: 500, 500;w=86400`, `x-ratelimit-remaining: 290` and `x-ratelimit-reset: 10927` (seconds until the quota is full again). Polling every 10 s used that quota up in about 83 minutes, which is why the aircraft now come from adsb.fi (#182), which sends no such headers but allows at most 1 request per second. The device must not crash, must not hammer a server that is in trouble, and must never pretend the sky is empty when it simply has no data.

### Decision

1. **Every fetcher has a state** (`fetchhealth::State` in `firmware/src/data/fetch_health.h`): idle (nothing to fetch yet), ok, no network (Wi-Fi down, nothing sent), no internet (Wi-Fi up, but the name lookup fails or another server cannot be reached either; aircraft only, #14), server unreachable (DNS, TLS or timeout), server error (an HTTP error other than 429), rate limited (HTTP 429, or the quota is used up) and bad data (HTTP 200 that could not be read). Each change of state gives one serial log line.
2. **Exponential backoff with a cap and jitter.** After a failure the next try waits the base delay, then twice as long each time up to the cap. Each delay is shortened by a random part of at most a quarter. A success resets it. Aircraft: every 10 s (`aircraftfetch::kIntervalMs`, the only place to change the poll interval); since style guide version 6 (#190) the aircraft use fixed retries instead, without jitter, so the countdown on the radar shows round numbers: 10 s, 30 s, 60 s and then every 2 min (`aircraftfetch::kRetryStepsMs`), back to 10 s after a success. Weather: every 15 min, retries from 10 s up to 15 min (about 10 s, 20 s, 40 s and so on, #236). When the aircraft can be fetched again after a failure, the internet is back, so weather that failed is tried once without waiting for its next retry (`weathercore::Schedule::aircraftState()`). While the weather keeps failing that happens at most once per 2 min (`weathercore::kEarlyGapMs`), so aircraft that come and go cause no burst, and the backoff goes on. Postcode lookup: retries from 30 s up to 10 min.
3. **Rate limits.** On HTTP 429 the device waits at least 1 minute, and as long as `Retry-After` asks. The aircraft (style guide version 6, `aircraftfetch::kRateLimitNoHintMs`) and the weather (`weathercore::kRateLimitNoHintMs`) wait at least 2 minutes when the answer has no `Retry-After`. When the aircraft server sends `x-ratelimit-*` headers (adsb.lol does, adsb.fi does not), they are read and logged with every answer; when `x-ratelimit-remaining` is 0, the list of that answer is still shown, but the next request waits until `x-ratelimit-reset`. A 429 without `Retry-After` also uses `x-ratelimit-reset`. A wait is never longer than a day. While rate limited, a new place or range does not get around the wait, and neither does the early weather attempt.
4. **Never two requests within 2 s**, also not when the place or range changes quickly.
7. **Every attempt has a time limit of 8 s** (style guide version 6, #190), for connect, TLS and the answer together (`fetchbudget::kAttemptMs`). The Arduino core would wait up to 120 s for a TLS handshake and forever for an answer on an open but silent connection, so `HttpsGet` gives each stage a share of the time and reads the answer in its own loop that stops at the deadline. The one thing it cannot cut short is the DNS lookup of the core (up to 15 s on a broken network). The screen therefore never waits for a request to return: `AircraftClient::status().fetchingForMs` tells how long the running request takes, and past 8 s the radar can show "no answer" anyway.
8. **Nothing that waits for the network runs in the UI loop** (#190). The aircraft have their own task; the postcode lookup, the IP location and the weather share one background task (`BackgroundFetcher`) that runs them one after the other. Only one HTTPS request runs at a time on the whole board, so two TLS sessions never take the internal memory together. The only exception is saving a profile on the profile web page, which looks the postcode up while the phone waits for the answer.
5. **Old data.** Aircraft stand still between lists. When no new list has arrived for 30 s (at 900 km/h an aircraft flies 7.5 km in that time) they turn grey, after 60 s they are taken off the radar and the list (style guide, "Vliegtuigen zonder nieuwe gegevens", `radarAircraftAge()` in `ui/radar_no_data_logic.h`, #14). These limits fit a fetch every 10 s; when the aircraft are fetched less often than once per 15 s they become 2 and 4 times the interval. Weather is kept for 2 hours (`weathercore::kStaleMs`), then the weather screen goes back to its "no weather yet" texts.
6. **"Geen vliegtuigen in bereik" only when it is true.** The radar only shows it for an empty list from a working fetch. While fetching fails, or an attempt has had no answer for 8 s, and no aircraft are left, the radar shows "Geen gegevens" with the reason ("Geen internet", "Geen antwoord" also for an error code or an unreadable answer, "Te druk" for 429), the time until the next try and an "Opnieuw" button (`AircraftClient::retryNow()`), from `AircraftClient::status()` through `radarNoDataView()` (#14).

### Consequences

- The handling does not depend on the source: headers that are missing are simply ignored. Should a source with a daily quota be used again, the radar stops asking when the quota is used up instead of earning 429 answers.
- The rules are in pure headers and covered by native tests (`test_fetch_health.cpp`, plus the schedule tests in `test_aircraft.cpp` and `test_weather.cpp`).

## 6. Licenses and terms for gift and sale

Status: findings recorded (issue #73). The choices below are open until Mick and Maarten decide them.

### Context

The radar will be given away and may be sold later. The full inventory of libraries, fonts, assets and data services, with sources, is in [licenses.md](licenses.md). The texts that must ship with the device are in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

### Findings

1. **All libraries and fonts allow commercial use** (MIT, BSD, zlib, Apache 2.0, SIL OFL 1.1, LGPL 2.1). They require copyright notices and license texts with the device. The LGPL 2.1 of the Arduino-ESP32 core also requires that the receiver can rebuild the firmware, which the public source covers.
2. **adsb.lol now limits keyless use to 500 requests per day per IP.** The firmware asks every 10 seconds (8,640 per day), so a gift device stops showing aircraft after about 83 minutes per day. Free keys give 1,000 (adhoc) or 7,200 (feeder) per day, for personal use only. Commercial use needs a sponsor plan (20 to 999 euro per month). This replaces "free, no key" in decision 1.
3. **adsb.lol data is ODbL.** Commercial use is allowed, but public display needs a notice that the data comes from adsb.lol under the ODbL.
4. **adsb.fi is personal and non-commercial only** and forbids reselling. It cannot be the fallback in a sold device without an agreement.
5. **The firmware still uses Open-Meteo**, whose free API is non-commercial only. Decision 4 chose MET Norway, which allows commercial use with credit.
6. **PDOK** is free and open; the exact license of the Locatieserver data is not yet confirmed.
7. **The NTP Pool forbids `pool.ntp.org` as default in shipped products.** A vendor zone is needed, or only Google Public NTP is used.
8. **No IP location service is used.**
9. **A sold device is radio equipment:** CE marking under the Radio Equipment Directive, its cybersecurity rules (from August 2025) and later the Cyber Resilience Act (from 11 December 2027) apply, plus rules such as RoHS and WEEE. Only outlined, not researched in detail.

Note: these findings were written before the aircraft moved to adsb.fi (#182) and before the IP location fallback via FreeIPAPI (#183). Findings 2, 4 and 8 have to be checked again against that.

### Open decisions

See "Open decisions for Mick and Maarten" in [licenses.md](licenses.md): gift only or also sale, adsb.lol key and refresh rate, paid plans and who pays, where attributions appear, NTP vendor zone, CE marking, and the origin of the airplane SVGs.
