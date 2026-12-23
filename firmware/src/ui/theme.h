#pragma once

// UI theme from docs/design/stijlgids.md ("Stijlgids Modern", version 2).
// Colors, fonts and sizes live here so every screen looks the same.
//
// Colors are plain 0xRRGGBB values. lv_color_hex() is not constexpr in LVGL 8,
// so use theme::color(theme::kText) where an lv_color_t is needed.

#include <lvgl.h>

#include <stdint.h>

#include "altitude_band.h"

LV_FONT_DECLARE(font_space_grotesk_600_116);
LV_FONT_DECLARE(font_space_grotesk_600_96);
LV_FONT_DECLARE(font_space_grotesk_600_46);
LV_FONT_DECLARE(font_space_grotesk_600_26);
LV_FONT_DECLARE(font_space_grotesk_600_22);
LV_FONT_DECLARE(font_space_grotesk_600_20);
LV_FONT_DECLARE(font_space_grotesk_600_18);
LV_FONT_DECLARE(font_space_grotesk_500_20);
LV_FONT_DECLARE(font_inter_600_20);
LV_FONT_DECLARE(font_inter_600_18);
LV_FONT_DECLARE(font_inter_600_16);
LV_FONT_DECLARE(font_inter_600_15);
LV_FONT_DECLARE(font_inter_500_21);

namespace theme {

inline lv_color_t color(uint32_t rgb) { return lv_color_hex(rgb); }

// Day colors.
constexpr uint32_t kBackground = 0x0A0E13;     // Background of all screens
constexpr uint32_t kSurface = 0x121922;        // Cards, panels, round buttons
constexpr uint32_t kSurface2 = 0x1A2330;       // Badges, list dividers, progress track
constexpr uint32_t kLine = 0x1F2A36;           // Track of scroll bar and brightness bar
constexpr uint32_t kLineStrong = 0x2E3B4A;     // All range rings, button borders
constexpr uint32_t kText = 0xE8EEF5;           // Default text
constexpr uint32_t kTextWhite = 0xFFFFFF;      // Big numbers, titles, active page dot
constexpr uint32_t kText2 = 0xC9D3DE;          // Subtitles, date, time and count on the radar
constexpr uint32_t kMuted = 0x7C8B9C;          // Labels, ring labels, help text
constexpr uint32_t kInactive = 0x3A4756;       // Inactive page dots
constexpr uint32_t kAccent = 0x4CC9F0;         // Sweep, north arrow, home ring, primary buttons
constexpr uint32_t kAccentSurface = 0x16303B;  // Selected location profile
constexpr uint32_t kWarning = 0xFFC94A;        // Attention (estimated location)
constexpr uint32_t kWarningSurface = 0x2A2412;  // Background of the warning pill
constexpr uint32_t kError = 0xFF6B6B;          // No Wi-Fi, delete
constexpr uint32_t kSuccess = 0x7BE07B;        // Connected, postcode found
constexpr uint32_t kTextOnAccent = 0x0A0E13;   // Text on an accent button

// Altitude colors of the aircraft icon, index 0 to 4 (see altitudeColor()).
constexpr uint32_t kAltitudeDay[5] = {0xFF8A3D, 0xFFC94A, 0x7BE07B, 0x3FC8FF, 0xA99BFF};
constexpr uint32_t kAltitudeNight[5] = {0x8A5130, 0x8A7436, 0x467A49, 0x2C6B85, 0x5F5896};

// Night mode colors.
constexpr uint32_t kNightBackground = 0x000000;
constexpr uint32_t kNightRing = 0x171E26;   // All rings
constexpr uint32_t kNightText = 0x8E97A3;   // Callsign, time
constexpr uint32_t kNightMuted = 0x6E7785;  // Ring labels, N, moon
constexpr uint32_t kNightSweepLine = 0x1D3A4A;
constexpr uint32_t kNightDotActive = 0x4A5462;
constexpr uint32_t kNightDotInactive = 0x1F262E;

// Maps an altitude in meters to the 0 to 4 index of the altitude colors:
// below 1 km, 1 to 3 km, 3 to 6 km, 6 to 9 km, above 9 km.
constexpr int altitudeBand(int altitudeMeters) { return altitudeBandMeters(altitudeMeters); }

inline lv_color_t altitudeColor(int altitudeMeters, bool night) {
  const int band = altitudeBand(altitudeMeters);
  return color(night ? kAltitudeNight[band] : kAltitudeDay[band]);
}

// Icon color of an aircraft from its altitude. Use this everywhere an
// aircraft is shown (radar, list, detail card), so the colors always match.
inline lv_color_t aircraftColor(const Aircraft& a, bool night) {
  const int band = aircraftAltitudeBand(a);
  return color(night ? kAltitudeNight[band] : kAltitudeDay[band]);
}

// Fonts. Space Grotesk for digits and titles, Inter for other text. Smallest
// text is 15 px and small text is always Inter 600; Inter 500 is only used for
// the date on the clock. The 116 and 96 px fonts only contain "0-9 : degree -".
// Sizes in the design that are not listed here (28, 24, 21, 19, 17) use the
// nearest size below.
inline const lv_font_t* const kFontClock = &font_space_grotesk_600_116;        // Digits and ':'
inline const lv_font_t* const kFontTemperature = &font_space_grotesk_600_96;   // Digits, degree, '-'
inline const lv_font_t* const kFontCallsignLarge = &font_space_grotesk_600_46;  // Detail card
inline const lv_font_t* const kFontTitle = &font_space_grotesk_600_26;         // Status titles, detail values
inline const lv_font_t* const kFontScreenTitle = &font_space_grotesk_600_22;   // "Instellingen", "In de buurt"
inline const lv_font_t* const kFontDistance = &font_space_grotesk_600_20;      // Distance in the list
inline const lv_font_t* const kFontNorth = &font_space_grotesk_600_18;         // N indicator
inline const lv_font_t* const kFontCorner = &font_space_grotesk_500_20;        // Time and count on the radar

inline const lv_font_t* const kFontValue = &font_inter_600_20;     // Values on the weather screen
inline const lv_font_t* const kFontCallsign = &font_inter_600_18;  // Callsigns (radar and list), airline, profile name
inline const lv_font_t* const kFontButton = &font_inter_600_16;    // Buttons
inline const lv_font_t* const kFontSmall = &font_inter_600_15;     // Labels, ring labels, subtitles, help text
inline const lv_font_t* const kFontDate = &font_inter_500_21;      // Date on the clock

// Screen geometry, round 480 x 480 panel with the center at (240, 240).
constexpr int kScreenSize = 480;
constexpr int kCenter = 240;
constexpr int kContentRadius = 180;  // The radar stays inside this radius
constexpr int kEdgeRadius = 240;     // Outer edge of the screen
constexpr int kEdgeMargin = 10;      // Minimum distance to the round edge

// The band between kContentRadius and kEdgeRadius is only for: the N
// indicator (top), aircraft count (top left), time (top right) and the page
// dots (bottom).
constexpr int kMinTouchSize = 48;  // Touch targets are at least 48 x 48 px

// Line widths are whole pixels (LVGL has no 1.5 px lines).
constexpr int kRingWidthInner = 1;  // Rings 1 to 3
constexpr int kRingWidthOuter = 2;  // Ring 4
constexpr int kSweepLineWidth = 2;
constexpr int kCardRadius = 18;
constexpr int kPanelRadius = 20;  // Panels are 20 to 22
constexpr int kButtonHeight = 48;
constexpr int kButtonRadius = kButtonHeight / 2;  // Pill shape

// Page dots: three 48 x 48 touch targets side by side, top left at (168, 428).
constexpr int kPageDotsX = 168;
constexpr int kPageDotsY = 428;
constexpr int kPageDotActiveWidth = 20;  // Pill, white
constexpr int kPageDotHeight = 8;
constexpr int kPageDotRadius = 4;

// Radar screen. Rings at radius 45, 90, 135 and 180 px: 10, 20, 30 and 40 km
// at the 40 km range, so 4.5 px per km.
constexpr int kRingCount = 4;
constexpr int kRingRadius[kRingCount] = {45, 90, 135, 180};
// Ring labels (style guide v3, "Ringlabels"): centered on the north axis, just
// inside their ring, top of the box at y = 240 - radius + 4 (see
// radarRingLabelTopY() in radar_logic.h). Each label sits in its own box in
// the background color so it stays readable over the sweep and ring lines.
constexpr int kRingLabelPadX = 4;
constexpr int kRingLabelPadY = 1;
constexpr int kRingLabelRadius = 4;
constexpr int kNorthLabelTopY = 24;
constexpr int kNorthArrowTopY = 50;  // 12 x 9 px triangle in accent
constexpr int kNorthArrowWidth = 12;
constexpr int kNorthArrowHeight = 9;
constexpr int kHomeDotSize = 8;
constexpr int kHomeRingSize = 20;  // Diameter, 2 px wide, in accent
constexpr int kHomeRingWidth = 2;
// Sweep: a 2 px line in accent from the center to the outer ring (at night in
// kNightSweepLine), and in the day two fans in accent trailing the line.
constexpr int kRadarSweepSeconds = 6;  // One revolution
constexpr int kRadarSweepSecondsNight = 14;
constexpr int kSweepRadius = 180;
constexpr int kSweepFanWideDeg = 30;
constexpr int kSweepFanWideOpaPercent = 7;
constexpr int kSweepFanNarrowDeg = 12;
constexpr int kSweepFanNarrowOpaPercent = 12;
// Time between sweep steps: 40 ms is 25 steps per second. Only the slice the
// sweep passed over is redrawn per step (see sweepDirtyArea()).
constexpr int kSweepFrameMs = 40;
constexpr int kAircraftIconSize = 26;  // With callsign
constexpr int kAircraftIconSizeNoLabel = 22;
constexpr int kCallsignOffsetX = 16;     // From the center of the icon
constexpr int kCallsignFlipX = 320;      // From this x the label goes left of the icon
constexpr int kRadarLabelCount = 4;      // Only the nearest aircraft get a callsign
constexpr int kRadarLabelCountNight = 3;
constexpr int kCornerBoxWidth = 60;   // Aircraft count and time boxes
constexpr int kCornerBoxHeight = 24;
constexpr int kCountBoxX = 65;
constexpr int kTimeBoxX = 355;
constexpr int kCornerBoxY = 83;

// Notices on the radar (style guide v5, "Meldingen op de radar"): 7d "Geen
// vliegtuigen in bereik", 7f "Vliegtuigen zoeken" and 7g "Geen gegevens" share
// one panel under the home point. Positions are offsets of the element's
// center from the screen center (LV_ALIGN_CENTER), positive is right and down.
constexpr int kNoticePanelY = 105;
constexpr int kNoticePanelWidth = 280;  // Background color, covers rings and sweep
constexpr int kNoticePanelHeight = 122;
constexpr int kNoticePanelRadius = 24;
constexpr int kNoticeTitleY = 66;         // Inter 600 20 px
constexpr int kNoticeWarningTitleX = 15;  // 7g: the title moves right of the triangle
constexpr int kNoticeWarningIconX = -79;  // 7g: warning triangle, 8 px left of the title
constexpr int kNoticeWarningIconSize = 22;
constexpr int kNoticeWarningLineWidth = 2;
constexpr int kNoticeLineY = 91;          // Second line, Inter 600 15 px
constexpr int kNoticeButtonY = 136;       // 48 px high, radius 24, 2 px border
constexpr int kNoticeButtonBorder = 2;
constexpr int kNoticeButtonWidthNoAircraft = 176;  // "Bereik vergroten"
constexpr int kNoticeButtonWidthNoData = 130;      // "Opnieuw"
constexpr int kNoticeSearchY = 136;                // 7f: line with the moving aircraft
constexpr int kNoticeSearchLineWidth = 156;
constexpr int kNoticeSearchLineHeight = 2;
constexpr int kNoticeSearchIconSize = 22;  // Radar icon, heading 90 degrees

// Notice colors, day and night (style guide, "Meldingen op de radar", "Kleuren").
constexpr uint32_t kNoticeWarningNight = 0x8A7436;    // 7g title and triangle at night
// Aircraft, callsigns and count without new data for 30 s, at night (style
// guide, "Vliegtuigen zonder nieuwe gegevens"); by day they use kMuted.
constexpr uint32_t kStaleNight = 0x4A5462;
constexpr uint32_t kNoticeButtonBorderNight = 0x4A5462;
constexpr uint32_t kNoticeButtonDisabledNight = 0x4A5462;
constexpr uint32_t kNoticeSearchLineNight = 0x1F262E;
constexpr uint32_t kNoticeTailDay[4] = {0x4CC9F0, 0x3C9AB9, 0x2B6C82, 0x1A3D4A};
constexpr uint32_t kNoticeTailNight[4] = {0x6E7785, 0x525964, 0x373C42, 0x1C1E21};

// "Locatie geschat" on the radar (#71), from artboard 7e of the design
// (StatusLocatie): a pill in Let op at the place of "40 km", the home point in
// Let op with a wider ring, and a notice card under the home point.
constexpr int kEstimatedPillTopY = 70;       // Top of the pill
constexpr int kEstimatedPillHeight = 34;     // Radius is half of it
constexpr int kEstimatedPillPadX = 14;
constexpr int kEstimatedPillGap = 7;         // Between the pin and the text
constexpr int kEstimatedPinSize = 16;        // Box of the pin icon
constexpr int kEstimatedPinLineWidth = 2;
constexpr int kEstimatedHomeRingSize = 46;   // Diameter, 2 px wide, in Let op
constexpr int kEstimatedNoticeX = 95;        // Left of the card
constexpr int kEstimatedNoticeY = 322;       // Top of the card
constexpr int kEstimatedNoticeWidth = 290;
constexpr int kEstimatedNoticePadX = 16;
constexpr int kEstimatedNoticePadY = 12;
constexpr int kEstimatedNoticeGap = 3;       // Between title (16 px, white) and text (15 px, Tekst 2)

// Clock screen. Vertical positions are offsets of the element's center from
// the screen center, measured from docs/design/schermen/klok.png.
constexpr int kClockArcRadius = 200;  // Center line of the seconds arc
constexpr int kClockArcWidth = 4;
constexpr int kClockTickOuterRadius = 188;
constexpr int kClockTickLengthHour = 12;  // Every 5 minutes, in Gedempt
constexpr int kClockTickLengthMinute = 6;  // Other minutes, in Lijn sterk
constexpr int kClockTickWidth = 2;
constexpr int kClockProfileY = -118;
constexpr int kClockTimeY = -36;
constexpr int kClockDateY = 48;
constexpr int kClockButtonY = 114;
constexpr int kClockButtonPadX = 20;
// Weather screen, measured from docs/design/schermen/weer.png. Vertical
// positions are offsets of the element's center from the screen center.
constexpr int kWeatherTitleY = -168;
constexpr int kWeatherMainY = -104;       // Big icon and temperature
constexpr int kWeatherIconSize = 80;
constexpr int kWeatherMainGap = 22;       // Space between big icon and temperature
constexpr int kWeatherDescriptionY = -50;
constexpr int kWeatherStatY = 4;          // Center of the label and value pair
constexpr int kWeatherStatX = 70;         // Distance of each column from the center
constexpr int kWeatherStatWidth = 130;
constexpr int kWeatherStatGap = 2;
constexpr int kWeatherCardY = 93;
constexpr int kWeatherCardWidth = 308;
constexpr int kWeatherCardHeight = 124;
constexpr int kWeatherHourWidth = 64;
constexpr int kWeatherHourGap = 4;
constexpr int kWeatherHourIconSize = 32;
// Status screens (canvas artboards 7a "Verbinden met wifi" and 7c "Geen
// wifi", docs/design/schermen/status-*.png). Values are the top y of each
// element, centered horizontally unless noted.
constexpr int kStatusIconSize = 80;           // Wi-Fi symbol
constexpr int kStatusSpinnerRadius = 200;     // Center line of the turning arc
constexpr int kStatusSpinnerWidth = 5;
constexpr int kStatusSpinnerSweep = 90;       // Length of the arc in degrees
constexpr int kStatusSpinnerTurnMs = 1600;    // One full turn
constexpr int kConnectingIconY = 126;
constexpr int kConnectingTitleY = 222;
constexpr int kConnectingNetworkY = 262;
constexpr int kConnectingHelpY = 300;
constexpr int kConnectingHelpWidth = 300;
constexpr int kConnectingAttemptY = 372;
constexpr int kNoWifiRingRadius = 200;        // Thin ring in Lijn, 1 px
constexpr int kNoWifiIconY = 108;
constexpr int kNoWifiTitleY = 202;
constexpr int kNoWifiTextY = 244;
constexpr int kNoWifiTextWidth = 280;
constexpr int kNoWifiButtonsY = 320;
constexpr int kNoWifiButtonWidth = 140;       // Two buttons, 16 px apart
constexpr int kNoWifiButtonGap = 16;
constexpr int kNoWifiFooterY = 394;
constexpr int kStatusLineSpace = 4;           // Extra space between text lines
constexpr int kIconSize = 16;  // Home and aircraft icons next to text
constexpr int kIconGap = 8;

// List screen "In de buurt", measured from docs/design/schermen/lijst.png.
// Rows, scroll bar arc and their positions are in list_logic.h.
constexpr int kListCloseY = 19;          // Top of the 48 px round close button
constexpr int kListCloseCross = 14;      // The X inside it, 2 px lines
constexpr int kListTitleY = 75;          // Top of the title row (26 px high)
constexpr int kListTitleHeight = 26;
constexpr int kListTitleGap = 10;        // Between title and count badge
constexpr int kListBadgePadX = 9;
constexpr int kListIconCircle = 36;      // Round surface behind the icon
constexpr int kListIconCircleX = 6;      // From the left of the row
constexpr int kListIconSize = 20;
constexpr int kListTextX = 56;           // Callsign and detail line
constexpr int kListCallsignY = 9;
constexpr int kListDetailY = 32;
constexpr int kListDistancePadRight = 6;

}  // namespace theme
