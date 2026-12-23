# Licenses and terms (issue #73)

What the firmware, the simulator and the browser preview use, under which license or terms, and what that means when the Flight Radar is given away as a gift or sold. Checked on 23 December 2026 against the official pages linked in each row. This is an inventory, not legal advice. Anything marked **unconfirmed** could not be confirmed from an official source and must be checked again before selling.

The texts that must ship with the device are collected in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

## Summary

| Situation | Blocking? | Why |
|---|---|---|
| Gift, current firmware | **Yes, adsb.lol rate limit** | Without a key adsb.lol allows 500 requests per day per IP. The firmware asks every 10 s, which is 8,640 requests per day, so the radar stops after about 83 minutes each day (HTTP 429). |
| Gift, with fixes below | No | All libraries and fonts are permissive. Open-Meteo, adsb.lol (with a free key), PDOK and Google NTP allow personal use. Attribution and license texts must be added. |
| Sale | **Yes, until paid plans are chosen** | Open-Meteo free API (still in the firmware, although decision 4 chose MET Norway) and the adsb.lol free keys are non-commercial only. adsb.fi is non-commercial only and forbids reselling. The NTP Pool forbids `pool.ntp.org` as default in products. CE marking and related EU rules apply. |

## Data services

These are services the device or the preview calls over the internet. Their terms, not a software license, decide whether a gift or a sale is allowed.

| Service | Used by | License or terms | Gift (personal use) | Sale (commercial use) | Source |
|---|---|---|---|---|---|
| **adsb.lol** API (`api.adsb.lol/v2/point`) | Firmware (`data/aircraft_fetch_core.h`), `tools/record_aircraft.py`, `.github/workflows/live-data.yml` | Data under **ODbL 1.0**. Limits: no key 500 requests per day per IP; free "adhoc" key 1,000 per day; free feeder key 7,200 per day, personal use only; sponsor plans from 20 euro per month (6,000 per day) up to 999 euro per month (360,000 per day). Over quota gives HTTP 429. | Allowed, but the current 10 s interval (8,640 per day) exceeds every free tier. | Needs a sponsor plan: "personal, non-commercial use only" applies to the free feeder tier and commercial use needs a sponsorship. Whether one sponsor key may be built into many sold devices is **unconfirmed**. | [API docs](https://www.adsb.lol/docs/open-data/api/), [sponsor plans](https://www.adsb.lol/sponsor), [privacy and license](https://www.adsb.lol/docs/privacy-license) |
| ODbL itself (applies to adsb.lol data) | Same | Commercial use explicitly allowed (section 3.1). Public use of a "Produced Work" (for example a screen or web page showing the data) needs a notice that the content comes from the database and is available under the ODbL (section 4.3). Sharing the database or an extract (for example `recording_zaandam.h` or the `live-data` branch) must keep the ODbL and its notices (sections 4.2, 4.4). | Allowed with notice. | Allowed with notice. ODbL does not override the adsb.lol API usage terms above. | [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/), [summary](https://opendatacommons.org/licenses/odbl/summary/) |
| **adsb.fi** open data API | Named as fallback in `docs/decisions.md`; the parser accepts its format. The firmware does not call it today. | "personal, non-commercial use only"; "You must cite adsb.fi and include a link to our home page"; "You may not license, sell, rent, or lease any part of the data or the service"; 1 request per second. | Allowed with attribution and link. | **Not allowed** without a separate agreement ("contact us"). | [adsbfi/opendata README](https://github.com/adsbfi/opendata/blob/main/README.md) |
| **Open-Meteo** forecast API (`api.open-meteo.com`) | Firmware (`data/weather_core.h`), every 15 minutes | Free API: "You may only use the free API services for non-commercial purposes"; "commercial products" count as commercial; under 10,000 calls per day. Data under **CC BY 4.0**: credit with a link such as "Weather data by Open-Meteo.com" next to where the data is shown. Paid plans (API Standard, Professional, Enterprise) give a commercial license and an API key for `customer-api.open-meteo.com`. Prices are not listed on the pricing page (**unconfirmed**). | Allowed with attribution (96 calls per day per device is far below the limit). | **Not allowed on the free API.** Needs a paid plan. | [terms](https://open-meteo.com/en/terms), [licence](https://open-meteo.com/en/licence), [pricing](https://open-meteo.com/en/pricing) |
| **MET Norway** Locationforecast 2.0 (`api.met.no`) | Not used yet. Decision 4 in `docs/decisions.md` chose it for the weather screen because it allows commercial use, but the firmware still calls Open-Meteo. | Data under NLOD 2.0 and CC BY 4.0: "Credit should be given to The Norwegian Meteorological Institute, shortened MET Norway", for example "Data from MET Norway". Requests need an identifying User-Agent with contact details; keep below 20 requests per second per application; respect `Expires` and use `If-Modified-Since`. | Allowed with attribution. | Allowed: CC BY 4.0 permits commercial use. The MET pages do not mention commercial use explicitly. | [terms of service](https://api.met.no/doc/TermsOfService), [license](https://api.met.no/doc/License), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| **PDOK Locatieserver** (`api.pdok.nl/bzk/locatieserver`) | Firmware (`data/geocoder_core.h`), only when a postcode is entered | "gratis zoekservice die voor iedereen beschikbaar is", "open, gratis". PDOK says the license of each dataset is in its metadata in the Nationaal Georegister; several PDOK datasets are CC BY 4.0, which allows commercial use with attribution. The license of the Locatieserver data itself is **unconfirmed** (likely CC0 or CC BY 4.0). No rate limit is published. | Allowed. | Allowed as far as known; check the exact license and add attribution if it is CC BY 4.0. | [PDOK Locatieserver](https://www.pdok.nl/introductie/-/article/pdok-locatieserver-1), [PDOK copyright](https://www.pdok.nl/copyright) |
| **NTP Pool** (`pool.ntp.org`) | Firmware (`data/time_sync.cpp`) | Vendors "must absolutely not use the default pool.ntp.org zone names" as default configuration in an appliance. They should request a vendor zone; commercial or closed-source vendors are asked for a small contribution. Open-source projects should also get a vendor zone. | Tolerated for a single hobby device, but the rule targets anything shipped to others. | **Not allowed** as default. Needs a vendor zone (or use only another time service). | [NTP Pool vendors](https://www.ntppool.org/en/vendors.html) |
| **Google Public NTP** (`time.google.com`) | Firmware, second time server | Free, may be used for commercial products "subject to our terms of service" (Google API Terms of Service). No SLA. Google advises not to mix it with non-smeared servers such as the NTP Pool (leap seconds). | Allowed. | Allowed under the Google API Terms of Service. | [Google Public NTP FAQ](https://developers.google.com/time/faq) |
| IP location service | Named in issue #73 | Not used. The code has no IP location lookup; the location comes from a postcode or coordinates. | n/a | n/a | Code search of `firmware/src` |
| GitHub (Pages, `raw.githubusercontent.com`, Actions) | Browser preview only | Hosts the preview and the `live-data` files. Not part of the device. The preview republishes adsb.lol data, so the ODbL notice applies there too. | n/a | n/a | `.github/workflows/preview.yml`, `live-data.yml` |

## Software that ships in the firmware

| Component | Version | License | What it requires | Commercial use | Source |
|---|---|---|---|---|---|
| LVGL | 8.4.0 | MIT | Keep the copyright and permission notice "in all copies or substantial portions" | Yes | [LICENCE.txt](https://github.com/lvgl/lvgl/blob/v8.4.0/LICENCE.txt) |
| QR Code generator (Project Nayuki), bundled in LVGL `src/extra/libs/qrcode`, used by `lv_qrcode` on the setup screen | as in LVGL 8.4.0 | MIT | Keep the copyright and permission notice | Yes | [qrcodegen.c header](https://github.com/lvgl/lvgl/blob/v8.4.0/src/extra/libs/qrcode/qrcodegen.c) |
| Montserrat and Font Awesome symbols in LVGL's built-in fonts (`LV_FONT_MONTSERRAT_14/20/28` are enabled in `lv_conf.h`) | as in LVGL 8.4.0 | Montserrat: SIL OFL 1.1 (**unconfirmed**, the LVGL file only names `Montserrat-Medium.ttf`). Font Awesome Free: fonts SIL OFL 1.1, icons CC BY 4.0 | OFL: ship the copyright and license with the font. CC BY: attribution. Whether these fonts are still drawn anywhere, or can be switched off, is **unconfirmed** | Yes | [lv_font_montserrat_14.c](https://github.com/lvgl/lvgl/blob/v8.4.0/src/font/lv_font_montserrat_14.c), [Font Awesome Free license](https://fontawesome.com/license/free) |
| GFX Library for Arduino (Arduino_GFX) | ~1.5.9 | BSD license (copyright 2012 Adafruit Industries) | "Redistributions in binary form must reproduce the above copyright notice ... in the documentation and/or other materials provided with the distribution" | Yes | [license.txt](https://github.com/moononournation/Arduino_GFX/blob/master/license.txt) |
| ArduinoJson | 7.4.x | MIT | Keep the copyright and permission notice | Yes | [LICENSE.txt](https://github.com/bblanchon/ArduinoJson/blob/v7.4.3/LICENSE.txt) |
| Arduino-ESP32 core (WiFi, HTTPClient, WiFiClientSecure, WebServer, DNSServer, ESPmDNS, Preferences, Wire) | 2.0.17 (from `espressif32@^6.9.0`, **unconfirmed** exact version) | **LGPL 2.1** | When distributing a binary that links the library, the receiver must be able to relink it with a modified library, for example by getting the source or object files of the application (LGPL 2.1, section 6), plus the license text. Because this project is open source under MIT, offering the full source meets this. | Yes | [LICENSE.md](https://github.com/espressif/arduino-esp32/blob/2.0.17/LICENSE.md), [LGPL 2.1](https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html) |
| ESP-IDF (inside the Arduino core) with FreeRTOS, lwIP, Mbed TLS, newlib, wpa_supplicant | 4.4.x | ESP-IDF Apache 2.0; FreeRTOS MIT; lwIP BSD; Mbed TLS Apache 2.0; newlib BSD style; wpa_supplicant BSD | Apache 2.0: include the license and any NOTICE. BSD and MIT: keep the copyright notices in the documentation. The license of the precompiled Wi-Fi libraries is **unconfirmed** (not listed on the copyright page) | Yes | [ESP-IDF copyrights](https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32s3/COPYRIGHT.html), [ESP-IDF LICENSE](https://github.com/espressif/esp-idf/blob/master/LICENSE) |
| Inter (fonts converted in `firmware/src/ui/fonts`) | from google/fonts | SIL OFL 1.1, copyright The Inter Project Authors | Ship the copyright and license with the font; the converted fonts may not be sold on their own and may not use the reserved font name for a modified version (none is reserved here) | Yes, bundled in a product | `firmware/src/ui/fonts/OFL-Inter.txt`, [OFL](https://openfontlicense.org) |
| Space Grotesk (same folder) | from google/fonts | SIL OFL 1.1, copyright The Space Grotesk Project Authors | Same as Inter | Yes | `firmware/src/ui/fonts/OFL-SpaceGrotesk.txt` |
| adsb.lol recording (`firmware/src/data/recording_zaandam.h`) | 7 December 2026 | ODbL 1.0 (adsb.lol data) | Built into the fake aircraft firmware only, but also public in the repository: keep the ODbL notice (already in the file header) | Yes, with notice | See adsb.lol above |
| ST7701S register values (`firmware/src/ui/st7701_init.h`) | | Taken "from the Waveshare reference design". The license of the Waveshare demo code is **unconfirmed**. Register values are hardware settings, not creative code, but this was not checked. | Check | Check | Waveshare wiki (not checked) |
| Our own code | | MIT (`LICENSE`, copyright micro-botica) | Keep `LICENSE` | Yes | [LICENSE](../LICENSE) |

## Simulator and browser preview

The preview is published on GitHub Pages; it is not sold, but it is public.

| Component | License | What it requires | Source |
|---|---|---|---|
| LVGL, ArduinoJson, fonts | See above | Same notices | See above |
| SDL2 (native build, and Emscripten's SDL2 port in the browser build) | zlib license | Do not misrepresent the origin; an acknowledgement in the documentation is appreciated but not required | [SDL2 LICENSE.txt](https://github.com/libsdl-org/SDL/blob/SDL2/LICENSE.txt) |
| Emscripten (runtime code in `index.js`) | MIT or University of Illinois/NCSA | Keep the copyright notice | [Emscripten LICENSE](https://github.com/emscripten-core/emscripten/blob/main/LICENSE) |
| adsb.lol data on the `live-data` branch and in the preview | ODbL 1.0 | The preview says "Live data from adsb.lol" but does not mention the ODbL. Add "(ODbL)" with a link. | See adsb.lol above |

## Design assets

| Asset | Origin | Status |
|---|---|---|
| `docs/design/schermen`, `docs/design/opstartanimatie` (PNG, GIF) | Made for this project | Own work; not shipped in the firmware. |
| `docs/design/opstartanimatie/bron/*.svg` (airplane shapes) | The files carry a C2PA (content credentials) namespace, which suggests they were made or exported with a generative or design tool | **Unconfirmed** which tool and under which terms. Mick and Maarten should confirm who made them before they are used in a sold product or on packaging. |
| Icons in `firmware/src/ui/icons.cpp` (aircraft, home, weather, Wi-Fi) | Drawn in code by this project | Own work. |
| Inspiration: ESP32 Plane Radar on MakerWorld (README) | Inspiration only | If any file of that project (for example the enclosure) is reused, check its MakerWorld license first. **Unconfirmed** that nothing was copied. |

## Required actions

For a gift and for a sale:

1. **Stay within the adsb.lol limit.** Either request a free key (adhoc 1,000 per day or feeder 7,200 per day) and lower the request rate to fit (7,200 per day is one request every 12 s), or pause fetching when the radar is not visible. Issue #14 (rate limit handling) is the natural place. Until then the device stops showing aircraft after about 83 minutes per day.
2. **Show attribution on the device**, for example on an "About" or "Bronnen" screen or on the profile web page, and in the manual: "Aircraft data: adsb.lol (ODbL)", "Weather data by Open-Meteo.com (CC BY 4.0)" (or "Data from MET Norway" after a switch), "Location: PDOK" and, if adsb.fi is ever added, "adsb.fi" with a link.
3. **Ship the license texts** of [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) with the device: in the manual, on a printed card, or on a page the device links to (for example via a QR code). BSD and LGPL need the notices in "the documentation and/or other materials provided with the distribution".
4. **LGPL 2.1 (Arduino-ESP32):** tell the receiver where the full source is (this repository), so they can rebuild the firmware.
5. **Add "(ODbL)" with a link** to the adsb.lol text in the browser preview.
6. **Replace `pool.ntp.org`** with an NTP Pool vendor zone, or rely on `time.google.com` only (do not mix both, see Google's FAQ).

Only for a sale:

7. **Weather:** carry out decision 4 (switch to MET Norway, which allows commercial use with credit to MET Norway), or take an Open-Meteo paid plan (API Standard or higher) and use its API key.
8. **adsb.lol:** take a sponsor plan and check with adsb.lol whether one plan may serve all sold devices, and how many requests per device per day are allowed.
9. **Do not use adsb.fi** as a fallback in sold devices unless adsb.fi agrees in writing.
10. **Confirm the PDOK Locatieserver license** in the Nationaal Georegister and add attribution if it is CC BY 4.0.
11. **CE marking and EU rules** (see below).

## CE marking and other EU rules for a sale (rough outline)

The board has Wi-Fi and Bluetooth, so the finished product is radio equipment. Whoever puts it on the EU market under their own name becomes the manufacturer. This is only a rough outline; the details are **unconfirmed** and need advice from a test lab or the Dutch authorities (RDI, RVO).

- **Radio Equipment Directive 2014/53/EU (RED):** essential requirements for safety, EMC and radio spectrum. "CE marking can only be affixed after testing the product and performing the conformity assessment procedure". It is **unconfirmed** whether the Waveshare board or its ESP32-S3 module carries test reports that we can reuse. [European Commission, RED](https://single-market-economy.ec.europa.eu/sectors/electrical-and-electronic-engineering-industries-eei/radio-equipment-directive-red_en)
- **RED cybersecurity (Delegated Regulation 2022/30):** in application since August 2025 for internet-connected radio equipment (relevant: Wi-Fi password, setup hotspot, profile web page). It is repealed from 11 December 2027, when the **Cyber Resilience Act** main obligations apply. [same page](https://single-market-economy.ec.europa.eu/sectors/electrical-and-electronic-engineering-industries-eei/radio-equipment-directive-red_en)
- **Other rules to check (unconfirmed, not researched in detail):** RoHS (hazardous substances), WEEE (producer registration and take-back of electronics in the Netherlands), the General Product Safety Regulation, the power supply or USB adapter, and the 3D printed enclosure (material, heat).

## Open decisions for Mick and Maarten

1. **Gift only, or also sale?** Everything under "Only for a sale" follows from that choice.
2. **adsb.lol key:** request a free key (adhoc or feeder) now for the gift? Becoming a feeder needs an ADS-B receiver, which is extra hardware and outside this board.
3. **Refresh rate:** accept a slower refresh (for example 12 s, or only while the radar is visible) to stay within a free tier, or pay for a sponsor plan.
4. **For a sale:** which adsb.lol sponsor plan, whether the weather screen moves to MET Norway (decision 4) or uses a paid Open-Meteo plan, or other providers; who pays the monthly costs, and how that is covered by the price.
5. **Where the attributions and license texts appear:** a screen on the device, the profile web page, a printed card, or a web page.
6. **NTP:** request an NTP Pool vendor zone, or use only Google Public NTP.
7. **For a sale:** whether to pursue CE marking ourselves, and who becomes the legal manufacturer.
8. **Design SVGs:** confirm who made the airplane SVGs and under which terms.
