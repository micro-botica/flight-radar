#include "detail_card.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "detail_logic.h"
#include "icons.h"
#include "list_logic.h"
#include "lv_util.h"
#include "model/list_memory.h"
#include "radar_screen.h"
#include "theme.h"

static_assert(kDetailTileX * 2 + 2 * kDetailTileWidth + kDetailTileGap == theme::kScreenSize,
              "the tiles must be centered");
static_assert(kDetailArcRadius + kDetailArcWidth / 2 <= theme::kEdgeRadius - theme::kEdgeMargin,
              "the arc must keep the edge margin");

namespace {

using ui::setHidden;
using ui::setText;
using ui::setTextColor;

enum Tile { kTileAltitude, kTileSpeed, kTileDistance, kTileTrack, kTileCount };

// Data, kept also before the card exists: the aircraft the radar shows,
// nearest first, and the ICAO address of the one on the card. The list is only
// used when new aircraft arrive and when the card opens or pages, so it sits in
// PSRAM (#231). nullptr until the first aircraft; itemCount is 0 then.
Aircraft* items = nullptr;
int itemCount = 0;
char selected[sizeof(Aircraft::icao)] = {};
int selectedIndex = -1;
bool isOpen = false;
bool stale = false;  // No new data for a while: aircraft colors in Gedempt

// What the drawn parts show, so they only redraw when it changes.
int shownBand = -1;
bool shownStale = false;
int shownTrackDeg = -1;

lv_obj_t* card = nullptr;
lv_obj_t* arcObj = nullptr;
lv_obj_t* iconObj = nullptr;
lv_obj_t* callsignLabel = nullptr;
lv_obj_t* airlineLabel = nullptr;
lv_obj_t* subtitleLabel = nullptr;
lv_obj_t* valueLabels[kTileCount] = {};
lv_obj_t* subLabels[kTileCount] = {};
lv_obj_t* trackArrow = nullptr;
lv_obj_t* prevButton = nullptr;
lv_obj_t* nextButton = nullptr;
lv_obj_t* positionLabel = nullptr;

// Altitude color of the shown aircraft, or Gedempt when its data is old.
lv_color_t bandColor(int band) {
  return theme::color(stale ? theme::kMuted : theme::kAltitudeDay[band]);
}

lv_coord_t centerX(const lv_area_t& a) { return (a.x1 + a.x2 + 1) / 2; }
lv_coord_t centerY(const lv_area_t& a) { return (a.y1 + a.y2 + 1) / 2; }

void drawLine(lv_draw_ctx_t* ctx, const lv_draw_line_dsc_t* dsc, float x1, float y1, float x2,
              float y2) {
  const lv_point_t p1 = {static_cast<lv_coord_t>(lroundf(x1)), static_cast<lv_coord_t>(lroundf(y1))};
  const lv_point_t p2 = {static_cast<lv_coord_t>(lroundf(x2)), static_cast<lv_coord_t>(lroundf(y2))};
  lv_draw_line(ctx, dsc, &p1, &p2);
}

void initLine(lv_draw_line_dsc_t& dsc, uint32_t rgb) {
  lv_draw_line_dsc_init(&dsc);
  dsc.color = theme::color(rgb);
  dsc.width = 2;
  dsc.round_start = 1;
  dsc.round_end = 1;
}

// The X of the close button: two 2 px lines in white.
void onDrawCross(lv_event_t* e) {
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_target(e), &a);
  const float cx = centerX(a);
  const float cy = centerY(a);
  const float h = theme::kListCloseCross / 2;
  lv_draw_line_dsc_t dsc;
  initLine(dsc, theme::kTextWhite);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  drawLine(ctx, &dsc, cx - h, cy - h, cx + h, cy + h);
  drawLine(ctx, &dsc, cx + h, cy - h, cx - h, cy + h);
}

// The chevron of a page button. User data: -1 points left, 1 points right.
void onDrawChevron(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  const int dir = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(obj)));
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  const float cx = centerX(a) + dir * 2;  // The point sits a bit toward its side
  const float cy = centerY(a);
  const float h = 6.0f;
  lv_draw_line_dsc_t dsc;
  initLine(dsc, theme::kTextWhite);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  drawLine(ctx, &dsc, cx - dir * h * 0.6f, cy - h, cx, cy);
  drawLine(ctx, &dsc, cx, cy, cx - dir * h * 0.6f, cy + h);
}

// Arrow in Accent that points where the aircraft flies to.
void onDrawTrackArrow(lv_event_t* e) {
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_target(e), &a);
  const float rad = static_cast<float>(shownTrackDeg) * static_cast<float>(M_PI) / 180.0f;
  const float dx = sinf(rad);
  const float dy = -cosf(rad);
  const float cx = centerX(a);
  const float cy = centerY(a);
  const float len = kDetailTrackArrowSize / 2 - 2;
  const float hx = cx + dx * len;
  const float hy = cy + dy * len;
  lv_draw_line_dsc_t dsc;
  initLine(dsc, theme::kAccent);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  drawLine(ctx, &dsc, cx - dx * len, cy - dy * len, hx, hy);
  // Two short strokes back from the head, 40 degrees off the line.
  const float back = 5.0f;
  const float c = cosf(0.7f);
  const float s = sinf(0.7f);
  drawLine(ctx, &dsc, hx, hy, hx - back * (dx * c - dy * s), hy - back * (dy * c + dx * s));
  drawLine(ctx, &dsc, hx, hy, hx - back * (dx * c + dy * s), hy - back * (dy * c - dx * s));
}

// Aircraft icon next to the callsign, in the altitude color.
void onDrawIcon(lv_event_t* e) {
  if (shownBand < 0) return;
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_target(e), &a);
  iconDrawAircraft(lv_event_get_draw_ctx(e), centerX(a), centerY(a), kDetailIconSize, 45.0f,
                   bandColor(shownBand));
}

// Arc along the top edge in the altitude color, in two parts with a gap
// for the close button. LVGL angles: 0 is east, clockwise, so north is 270.
void onDrawArc(lv_event_t* e) {
  if (shownBand < 0) return;
  lv_draw_arc_dsc_t dsc;
  lv_draw_arc_dsc_init(&dsc);
  dsc.width = kDetailArcWidth;
  dsc.rounded = 1;
  dsc.color = bandColor(shownBand);
  const lv_point_t center = {theme::kCenter, theme::kCenter};
  const uint16_t r = kDetailArcRadius + kDetailArcWidth / 2;  // LVGL takes the outer radius
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_draw_arc(ctx, &dsc, &center, r, 270 - kDetailArcHalfDeg, 270 - kDetailArcGapHalfDeg);
  lv_draw_arc(ctx, &dsc, &center, r, 270 + kDetailArcGapHalfDeg, 270 + kDetailArcHalfDeg);
}

// Puts the selected aircraft on the card, touching only what changed.
// Closes the card when the aircraft is gone.
void refresh() {
  if (card == nullptr || !isOpen) return;
  selectedIndex = detailFindIndex(items, itemCount, selected);
  if (selectedIndex < 0) {
    detailCardClose();
    return;
  }

  DetailTexts t;
  detailTextsFor(items[selectedIndex], t);
  setText(callsignLabel, t.callsign);
  setTextColor(callsignLabel, theme::color(stale ? theme::kMuted : theme::kTextWhite));
  setText(airlineLabel, t.airline);
  setText(subtitleLabel, t.subtitle);
  setText(valueLabels[kTileAltitude], t.altitude);
  setText(subLabels[kTileAltitude], t.trend);
  setTextColor(subLabels[kTileAltitude],
               t.trendColored ? bandColor(t.band) : theme::color(theme::kMuted));
  setText(valueLabels[kTileSpeed], t.speed);
  setText(subLabels[kTileSpeed], t.knots);
  setText(valueLabels[kTileDistance], t.distance);
  setText(subLabels[kTileDistance], t.distanceDirection);
  setText(valueLabels[kTileTrack], t.track);
  setText(subLabels[kTileTrack], t.trackDirection);

  if (t.band != shownBand || stale != shownStale) {
    shownBand = t.band;
    shownStale = stale;
    lv_obj_invalidate(arcObj);
    lv_obj_invalidate(iconObj);
  }
  if (t.trackDeg != shownTrackDeg) {
    shownTrackDeg = t.trackDeg;
    lv_obj_invalidate(trackArrow);
  }

  char position[32];
  detailFormatPosition(selectedIndex, itemCount, position, sizeof(position));
  setText(positionLabel, position);
  setHidden(prevButton, itemCount < 2);
  setHidden(nextButton, itemCount < 2);
}

void page(int step) {
  if (!isOpen || itemCount < 2 || selectedIndex < 0) return;
  const int next = detailPageIndex(selectedIndex, itemCount, step);
  memcpy(selected, items[next].icao, sizeof(selected));
  refresh();
}

void onCloseClicked(lv_event_t*) { detailCardClose(); }

void onPageClicked(lv_event_t* e) {
  page(static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))));
}

// Swiping left shows the next aircraft, swiping right the previous one.
void onGesture(lv_event_t*) {
  lv_indev_t* indev = lv_indev_get_act();
  if (indev == nullptr) return;
  const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
  if (dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT) return;
  lv_indev_wait_release(indev);
  page(dir == LV_DIR_LEFT ? 1 : -1);
}

lv_obj_t* createLabel(lv_obj_t* parent, const lv_font_t* font, uint32_t rgb) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, theme::color(rgb), 0);
  lv_label_set_text(label, "");
  return label;
}

// A plain object without style that takes no touches.
lv_obj_t* createBox(lv_obj_t* parent) {
  lv_obj_t* obj = lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
  return obj;
}

// A text line centered on the screen, cut off with dots when too long.
lv_obj_t* createCenteredLine(const lv_font_t* font, uint32_t rgb, int y) {
  lv_obj_t* label = createLabel(card, font, rgb);
  lv_obj_set_width(label, kDetailTextWidth);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  return label;
}

// Round button of 48 px in Vlak. Swipes that start on it still page.
lv_obj_t* createRoundButton(lv_event_cb_t onClick, lv_event_cb_t onDraw, int userData) {
  lv_obj_t* button = lv_obj_create(card);
  lv_obj_remove_style_all(button);
  lv_obj_set_size(button, theme::kMinTouchSize, theme::kMinTouchSize);
  lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(button, theme::color(theme::kSurface), 0);
  lv_obj_set_style_bg_color(button, theme::color(theme::kSurface2), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
  lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(button, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
  void* data = reinterpret_cast<void*>(static_cast<intptr_t>(userData));
  lv_obj_set_user_data(button, data);
  lv_obj_add_event_cb(button, onClick, LV_EVENT_CLICKED, data);
  lv_obj_add_event_cb(button, onDraw, LV_EVENT_DRAW_MAIN_END, nullptr);
  return button;
}

// One tile: label on top, the value with its unit (or the arrow) next to it,
// and a line below. Returns the row that holds the value, for the unit.
lv_obj_t* createTile(Tile tile, const char* label, const char* unit) {
  const int col = tile % 2;
  const int row = tile / 2;
  lv_obj_t* box = createBox(card);
  lv_obj_set_pos(box, kDetailTileX + col * (kDetailTileWidth + kDetailTileGap),
                 kDetailTileY + row * (kDetailTileHeight + kDetailTileGap));
  lv_obj_set_size(box, kDetailTileWidth, kDetailTileHeight);
  lv_obj_set_style_radius(box, theme::kCardRadius, 0);
  lv_obj_set_style_bg_color(box, theme::color(theme::kSurface), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);

  lv_obj_t* title = createLabel(box, theme::kFontSmall, theme::kMuted);
  lv_label_set_text(title, label);
  lv_obj_set_pos(title, kDetailTilePadX, kDetailTileLabelY);

  // Value and unit side by side, bottoms lined up.
  lv_obj_t* valueRow = createBox(box);
  lv_obj_set_size(valueRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(valueRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(valueRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(valueRow, 6, 0);
  lv_obj_set_pos(valueRow, kDetailTilePadX, kDetailTileValueY);
  valueLabels[tile] = createLabel(valueRow, theme::kFontTitle, theme::kTextWhite);
  if (unit != nullptr) {
    lv_obj_t* unitLabel = createLabel(valueRow, theme::kFontSmall, theme::kText2);
    lv_label_set_text(unitLabel, unit);
    lv_obj_set_style_pad_bottom(unitLabel, 4, 0);  // Same baseline as the value
  }

  subLabels[tile] = createLabel(box, theme::kFontSmall, theme::kMuted);
  lv_obj_set_pos(subLabels[tile], kDetailTilePadX, kDetailTileSubY);
  return valueRow;
}

}  // namespace

void detailCardCreate(lv_obj_t* parent) {
  // Full screen in the background color. Clickable, so it swallows touches
  // that would otherwise reach the radar or the list underneath.
  card = lv_obj_create(parent);
  lv_obj_remove_style_all(card);
  lv_obj_set_size(card, theme::kScreenSize, theme::kScreenSize);
  lv_obj_set_style_bg_color(card, theme::color(theme::kBackground), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  // LVGL objects pass gestures on to their parent by default. The card pages
  // on them itself, and they must not reach the screens below.
  lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(card, onGesture, LV_EVENT_GESTURE, nullptr);
  lv_obj_add_flag(card, LV_OBJ_FLAG_HIDDEN);

  // The arc object only covers the top band where the arc is drawn.
  arcObj = createBox(card);
  lv_obj_set_pos(arcObj, theme::kCenter - 112, 32);
  lv_obj_set_size(arcObj, 224, 48);
  lv_obj_add_event_cb(arcObj, onDrawArc, LV_EVENT_DRAW_MAIN, nullptr);

  lv_obj_t* close = createRoundButton(onCloseClicked, onDrawCross, 0);
  lv_obj_align(close, LV_ALIGN_TOP_MID, 0, kDetailCloseY);

  // Icon and callsign, centered as one group.
  lv_obj_t* titleRow = createBox(card);
  lv_obj_set_size(titleRow, LV_SIZE_CONTENT, kDetailTitleHeight);
  lv_obj_set_flex_flow(titleRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(titleRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(titleRow, kDetailIconGap, 0);
  lv_obj_align(titleRow, LV_ALIGN_TOP_MID, 0, kDetailTitleY);
  iconObj = createBox(titleRow);
  lv_obj_set_size(iconObj, kDetailIconSize, kDetailIconSize);
  lv_obj_add_event_cb(iconObj, onDrawIcon, LV_EVENT_DRAW_MAIN, nullptr);
  callsignLabel = createLabel(titleRow, theme::kFontCallsignLarge, theme::kTextWhite);

  airlineLabel = createCenteredLine(theme::kFontCallsign, theme::kTextWhite, kDetailAirlineY);
  subtitleLabel = createCenteredLine(theme::kFontSmall, theme::kMuted, kDetailSubtitleY);

  createTile(kTileAltitude, "Hoogte", "m");
  createTile(kTileSpeed, "Snelheid", "km/u");
  createTile(kTileDistance, "Afstand", "km");
  lv_obj_t* trackRow = createTile(kTileTrack, "Richting", nullptr);
  trackArrow = createBox(trackRow);
  lv_obj_set_size(trackArrow, kDetailTrackArrowSize, kDetailTrackArrowSize);
  lv_obj_set_style_translate_y(trackArrow, -8, 0);  // Middle of the digits
  lv_obj_add_event_cb(trackArrow, onDrawTrackArrow, LV_EVENT_DRAW_MAIN, nullptr);

  prevButton = createRoundButton(onPageClicked, onDrawChevron, -1);
  lv_obj_set_pos(prevButton, kDetailPageButtonX, kDetailPageButtonY);
  nextButton = createRoundButton(onPageClicked, onDrawChevron, 1);
  lv_obj_set_pos(nextButton, theme::kScreenSize - kDetailPageButtonX - theme::kMinTouchSize,
                 kDetailPageButtonY);

  positionLabel = createCenteredLine(theme::kFontSmall, theme::kMuted, kDetailPositionY);
}

void detailCardOpen(const Aircraft& aircraft) {
  if (card == nullptr) return;
  if (detailFindIndex(items, itemCount, aircraft.icao) < 0) return;  // Not on the radar
  memcpy(selected, aircraft.icao, sizeof(selected));
  isOpen = true;
  refresh();
  if (!isOpen) return;
  setHidden(card, false);
  radarSetSweepPaused(true);  // The radar is hidden: no need to redraw it
}

void detailCardClose() {
  if (!isOpen) return;
  isOpen = false;
  selected[0] = '\0';
  selectedIndex = -1;
  if (card != nullptr) setHidden(card, true);
  radarSetSweepPaused(false);
}

bool detailCardIsOpen() { return isOpen; }

void detailCardSetAircraft(const Aircraft* list, int count, int rangeKm) {
  int idx[kDetailMaxAircraft];
  const int total = listCollect(list, count, rangeKm, idx, kDetailMaxAircraft);
  itemCount = total < kDetailMaxAircraft ? total : kDetailMaxAircraft;
  if (items == nullptr && itemCount > 0) {
    items = allocateList<Aircraft>(kDetailMaxAircraft);
    if (items == nullptr) itemCount = 0;  // No card for now, tried again on the next list
  }
  for (int i = 0; i < itemCount; i++) items[i] = list[idx[i]];
  refresh();
}

void detailCardSetStale(bool value) {
  if (value == stale) return;  // Called every loop by the firmware
  stale = value;
  refresh();
}
