#include "list_screen.h"

#include <stdint.h>
#include <string.h>

#include "icons.h"
#include "lv_util.h"
#include "navigation.h"
#include "theme.h"

static_assert(kListX * 2 + kListRowWidth == theme::kScreenSize, "the list must be centered");
static_assert(kListArcRadius + kListArcWidth / 2 <= theme::kEdgeRadius - theme::kEdgeMargin,
              "the scroll bar must keep the edge margin");

namespace {

using ui::setHidden;
using ui::setText;

// What the icon of a row shows. The circle redraws only when this changes.
struct IconState {
  int headingDeg;
  int band;
  bool stale;
};

// Data, kept also before the screen exists.
Aircraft rowData[kListMaxRows] = {};
int rowCount = 0;
int totalCount = 0;
bool hasData = false;  // Like the radar: no "nothing here" before the first list
bool failing = false;  // Fetching fails: an empty list means "unknown"
bool stale = false;    // Icons, callsigns and count in Gedempt
ListSelectFn selectFn = nullptr;

// Objects. Rows are created when first needed and then reused.
lv_obj_t* view = nullptr;  // Scrolling area with the rows
lv_obj_t* countBadge = nullptr;  // Hidden while the count is unknown
lv_obj_t* countLabel = nullptr;
lv_obj_t* emptyLabel = nullptr;
lv_obj_t* arcObj = nullptr;
lv_obj_t* rows[kListMaxRows] = {};
lv_obj_t* circles[kListMaxRows] = {};
lv_obj_t* callsigns[kListMaxRows] = {};
lv_obj_t* details[kListMaxRows] = {};
lv_obj_t* distances[kListMaxRows] = {};
IconState iconStates[kListMaxRows] = {};
ListArcThumb shownThumb = {false, 0, 0};

int indexOf(lv_obj_t* obj) {
  return static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(obj)));
}

void onCloseClicked(lv_event_t*) { navGoTo(Screen::Radar); }

// The X of the close button, two 2 px lines in white.
void onDrawCross(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  const lv_coord_t cx = (a.x1 + a.x2 + 1) / 2;
  const lv_coord_t cy = (a.y1 + a.y2 + 1) / 2;
  const lv_coord_t h = theme::kListCloseCross / 2;
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = theme::color(theme::kTextWhite);
  dsc.width = 2;
  dsc.round_start = 1;
  dsc.round_end = 1;
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  const lv_point_t p1 = {static_cast<lv_coord_t>(cx - h), static_cast<lv_coord_t>(cy - h)};
  const lv_point_t p2 = {static_cast<lv_coord_t>(cx + h), static_cast<lv_coord_t>(cy + h)};
  const lv_point_t p3 = {static_cast<lv_coord_t>(cx + h), static_cast<lv_coord_t>(cy - h)};
  const lv_point_t p4 = {static_cast<lv_coord_t>(cx - h), static_cast<lv_coord_t>(cy + h)};
  lv_draw_line(ctx, &dsc, &p1, &p2);
  lv_draw_line(ctx, &dsc, &p3, &p4);
}

// The aircraft icon on top of its round surface.
void onDrawIcon(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  const IconState& s = iconStates[indexOf(obj)];
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  iconDrawAircraft(lv_event_get_draw_ctx(e), (a.x1 + a.x2 + 1) / 2, (a.y1 + a.y2 + 1) / 2,
                   theme::kListIconSize, static_cast<float>(s.headingDeg),
                   theme::color(s.stale ? theme::kMuted : theme::kAltitudeDay[s.band]));
}

// Scroll bar: the track in Lijn and the thumb in Accent, around the screen
// center. The object only covers the right edge, so it redraws little.
void onDrawArc(lv_event_t* e) {
  if (!shownThumb.visible) return;
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_draw_arc_dsc_t dsc;
  lv_draw_arc_dsc_init(&dsc);
  dsc.width = kListArcWidth;
  dsc.rounded = 1;
  const lv_point_t center = {theme::kCenter, theme::kCenter};
  // LVGL takes the outer radius; the line grows inward.
  const uint16_t r = kListArcRadius + kListArcWidth / 2;
  dsc.color = theme::color(theme::kLine);
  lv_draw_arc(ctx, &dsc, &center, r, kListArcStartDeg % 360,
              (kListArcStartDeg + kListArcSpanDeg) % 360);
  dsc.color = theme::color(theme::kAccent);
  lv_draw_arc(ctx, &dsc, &center, r, static_cast<uint16_t>(shownThumb.startDeg % 360),
              static_cast<uint16_t>(shownThumb.endDeg % 360));
}

void updateArc() {
  if (view == nullptr) return;
  const ListArcThumb t = listArcThumb(rowCount, lv_obj_get_scroll_y(view));
  if (t.visible == shownThumb.visible && t.startDeg == shownThumb.startDeg &&
      t.endDeg == shownThumb.endDeg) {
    return;
  }
  shownThumb = t;
  lv_obj_invalidate(arcObj);
}

// At the top of the list the view does not take downward drags, so a swipe
// down there is a gesture that closes the list (LVGL would otherwise pick the
// view for the drag, even without elastic overscroll, and send no gesture).
void updateScrollDir() {
  if (view == nullptr) return;
  const lv_dir_t dir = lv_obj_get_scroll_y(view) > 0 ? LV_DIR_VER : LV_DIR_BOTTOM;
  if (lv_obj_get_scroll_dir(view) != dir) lv_obj_set_scroll_dir(view, dir);
}

void onScroll(lv_event_t*) {
  updateArc();
  updateScrollDir();
}

void onRowClicked(lv_event_t* e) {
  const int i = indexOf(lv_event_get_current_target(e));
  if (i < 0 || i >= rowCount || selectFn == nullptr) return;
  selectFn(rowData[i]);
}

lv_obj_t* createLabel(lv_obj_t* parent, const lv_font_t* font, uint32_t rgb) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, theme::color(rgb), 0);
  lv_label_set_text(label, "");
  return label;
}

// The look of the parts of a row, shared by all rows. Styles set on the objects
// themselves would take almost 0.3 kB of internal memory for every row, and the
// rows are never deleted (#231).
struct RowStyles {
  lv_style_t row;
  lv_style_t rowPressed;
  lv_style_t circle;
  lv_style_t callsign;
  lv_style_t detail;
  lv_style_t distance;
};

void initLabelStyle(lv_style_t* style, const lv_font_t* font, uint32_t rgb, int x, int y) {
  lv_style_init(style);
  lv_style_set_text_font(style, font);
  lv_style_set_text_color(style, theme::color(rgb));
  lv_style_set_x(style, static_cast<lv_coord_t>(x));
  lv_style_set_y(style, static_cast<lv_coord_t>(y));
}

RowStyles& rowStyles() {
  static RowStyles s;
  static bool ready = false;
  if (ready) return s;
  ready = true;

  lv_style_init(&s.row);
  lv_style_set_width(&s.row, kListRowWidth);
  lv_style_set_height(&s.row, kListRowHeight);
  lv_style_set_border_side(&s.row, LV_BORDER_SIDE_TOP);
  lv_style_set_border_width(&s.row, 1);
  lv_style_set_border_color(&s.row, theme::color(theme::kSurface2));

  lv_style_init(&s.rowPressed);
  lv_style_set_bg_color(&s.rowPressed, theme::color(theme::kSurface));
  lv_style_set_bg_opa(&s.rowPressed, LV_OPA_COVER);

  lv_style_init(&s.circle);
  lv_style_set_width(&s.circle, theme::kListIconCircle);
  lv_style_set_height(&s.circle, theme::kListIconCircle);
  lv_style_set_x(&s.circle, theme::kListIconCircleX);
  lv_style_set_y(&s.circle, (kListRowHeight - theme::kListIconCircle) / 2);
  lv_style_set_radius(&s.circle, LV_RADIUS_CIRCLE);
  lv_style_set_bg_color(&s.circle, theme::color(theme::kSurface));
  lv_style_set_bg_opa(&s.circle, LV_OPA_COVER);

  initLabelStyle(&s.callsign, theme::kFontCallsign, theme::kText, theme::kListTextX,
                 theme::kListCallsignY);
  initLabelStyle(&s.detail, theme::kFontSmall, theme::kMuted, theme::kListTextX,
                 theme::kListDetailY);
  initLabelStyle(&s.distance, theme::kFontDistance, theme::kText, -theme::kListDistancePadRight,
                 0);
  lv_style_set_align(&s.distance, LV_ALIGN_RIGHT_MID);
  return s;
}

lv_obj_t* createRowLabel(lv_obj_t* row, lv_style_t* style) {
  lv_obj_t* label = lv_label_create(row);
  lv_obj_add_style(label, style, 0);
  lv_label_set_text(label, "");
  return label;
}

// One row: divider on top, icon circle, callsign with the detail line below
// it, and the distance on the right. Only the row itself is clickable; drags
// scroll the list and swipes bubble up to the screen.
void createRow(int i) {
  RowStyles& styles = rowStyles();
  lv_obj_t* row = lv_obj_create(view);
  lv_obj_remove_style_all(row);
  lv_obj_add_style(row, &styles.row, 0);
  lv_obj_add_style(row, &styles.rowPressed, LV_STATE_PRESSED);
  lv_obj_set_y(row, i * kListRowHeight);
  lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_user_data(row, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
  lv_obj_add_event_cb(row, onRowClicked, LV_EVENT_CLICKED, nullptr);

  lv_obj_t* circle = lv_obj_create(row);
  lv_obj_remove_style_all(circle);
  lv_obj_add_style(circle, &styles.circle, 0);
  lv_obj_clear_flag(circle, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(circle, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_user_data(circle, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
  lv_obj_add_event_cb(circle, onDrawIcon, LV_EVENT_DRAW_MAIN_END, nullptr);

  lv_obj_t* callsign = createRowLabel(row, &styles.callsign);
  lv_obj_t* detail = createRowLabel(row, &styles.detail);
  lv_obj_t* distance = createRowLabel(row, &styles.distance);

  rows[i] = row;
  circles[i] = circle;
  callsigns[i] = callsign;
  details[i] = detail;
  distances[i] = distance;
  iconStates[i] = {-1, -1, false};  // Forces the first draw
}

// Puts the stored data on the screen, touching only what changed.
void refresh() {
  if (view == nullptr) return;
  char count[8];
  snprintf(count, sizeof(count), "%d", totalCount);
  setText(countLabel, count);
  ui::setTextColor(countLabel, theme::color(stale ? theme::kMuted : theme::kText2));
  setHidden(countBadge, !listCountKnown(hasData, totalCount, failing));
  const char* emptyText = listEmptyText(hasData, failing);
  if (emptyText != nullptr) setText(emptyLabel, emptyText);
  setHidden(emptyLabel, rowCount > 0 || emptyText == nullptr);

  for (int i = 0; i < kListMaxRows; i++) {
    if (i >= rowCount) {
      if (rows[i] != nullptr) setHidden(rows[i], true);
      continue;
    }
    if (rows[i] == nullptr) createRow(i);
    setHidden(rows[i], false);

    ListRow r;
    listRowFor(rowData[i], r);
    setText(callsigns[i], r.callsign);
    ui::setTextColor(callsigns[i], theme::color(stale ? theme::kMuted : theme::kText));
    setText(details[i], r.detail);
    setText(distances[i], r.distance);
    IconState& s = iconStates[i];
    if (s.headingDeg != r.headingDeg || s.band != r.band || s.stale != stale) {
      s.headingDeg = r.headingDeg;
      s.band = r.band;
      s.stale = stale;
      lv_obj_invalidate(circles[i]);
    }
  }

  // Fewer rows than before: do not stay scrolled past the end.
  const int maxScroll = listMaxScroll(rowCount);
  if (lv_obj_get_scroll_y(view) > maxScroll) lv_obj_scroll_to_y(view, maxScroll, LV_ANIM_OFF);
  updateArc();
  updateScrollDir();
}

}  // namespace

void listScreenCreate(lv_obj_t* screen) {
  // Close button, round, 48 px, top center.
  lv_obj_t* close = lv_obj_create(screen);
  lv_obj_remove_style_all(close);
  lv_obj_set_size(close, theme::kMinTouchSize, theme::kMinTouchSize);
  lv_obj_align(close, LV_ALIGN_TOP_MID, 0, theme::kListCloseY);
  lv_obj_set_style_radius(close, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(close, theme::color(theme::kSurface), 0);
  lv_obj_set_style_bg_color(close, theme::color(theme::kSurface2), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(close, LV_OPA_COVER, 0);
  lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(close, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(close, onCloseClicked, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(close, onDrawCross, LV_EVENT_DRAW_MAIN_END, nullptr);

  // Title with the count badge next to it, centered as one group.
  lv_obj_t* titleRow = lv_obj_create(screen);
  lv_obj_remove_style_all(titleRow);
  lv_obj_set_size(titleRow, LV_SIZE_CONTENT, theme::kListTitleHeight);
  lv_obj_set_flex_flow(titleRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(titleRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(titleRow, theme::kListTitleGap, 0);
  lv_obj_clear_flag(titleRow, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(titleRow, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(titleRow, LV_ALIGN_TOP_MID, 0, theme::kListTitleY);

  lv_obj_t* title = createLabel(titleRow, theme::kFontScreenTitle, theme::kTextWhite);
  lv_label_set_text(title, "In de buurt");

  lv_obj_t* badge = lv_obj_create(titleRow);
  countBadge = badge;
  lv_obj_remove_style_all(badge);
  lv_obj_set_size(badge, LV_SIZE_CONTENT, theme::kListTitleHeight);
  lv_obj_set_style_min_width(badge, theme::kListTitleHeight, 0);
  lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(badge, theme::color(theme::kSurface2), 0);
  lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(badge, theme::kListBadgePadX, 0);
  lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(badge, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  countLabel = createLabel(badge, theme::kFontSmall, theme::kText2);

  // Scrolling area: exactly 5 rows visible. No elastic overscroll, so a
  // swipe down at the top is a gesture and closes the list.
  view = lv_obj_create(screen);
  lv_obj_remove_style_all(view);
  lv_obj_set_pos(view, kListX, kListTop);
  lv_obj_set_size(view, kListRowWidth, kListViewHeight);
  lv_obj_set_scroll_dir(view, LV_DIR_BOTTOM);  // See updateScrollDir()
  lv_obj_set_scrollbar_mode(view, LV_SCROLLBAR_MODE_OFF);
  lv_obj_clear_flag(view, LV_OBJ_FLAG_SCROLL_ELASTIC);
  lv_obj_add_event_cb(view, onScroll, LV_EVENT_SCROLL, nullptr);

  emptyLabel = createLabel(view, theme::kFontSmall, theme::kMuted);
  lv_obj_align(emptyLabel, LV_ALIGN_TOP_MID, 0, kListRowHeight);

  // Scroll bar arc. Covers only the right edge and is not clickable, so
  // touches reach the rows below it.
  arcObj = lv_obj_create(screen);
  lv_obj_remove_style_all(arcObj);
  // The arc spans 40 degrees above and below the center line: cos 40 is
  // more than 3/4 and sin 40 less than 2/3. The margin covers the round ends.
  const int arcOuter = kListArcRadius + kListArcWidth;
  const int arcLeft = theme::kCenter + kListArcRadius * 3 / 4 - kListArcWidth;
  const int arcHalf = arcOuter * 2 / 3 + kListArcWidth;
  lv_obj_set_pos(arcObj, arcLeft, theme::kCenter - arcHalf);
  lv_obj_set_size(arcObj, theme::kCenter + arcOuter - arcLeft, 2 * arcHalf);
  lv_obj_clear_flag(arcObj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(arcObj, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(arcObj, onDrawArc, LV_EVENT_DRAW_MAIN, nullptr);

  refresh();
}

void listScreenSetAircraft(const Aircraft* list, int count, int rangeKm) {
  int idx[kListMaxRows];
  totalCount = listCollect(list, count, rangeKm, idx, kListMaxRows);
  rowCount = totalCount < kListMaxRows ? totalCount : kListMaxRows;
  hasData = true;
  for (int i = 0; i < rowCount; i++) rowData[i] = list[idx[i]];
  refresh();
}

void listScreenClear() {
  rowCount = 0;
  totalCount = 0;
  hasData = false;
  refresh();
}

void listScreenSetNoData(bool value) {
  if (value == failing) return;  // Called every loop by the firmware
  failing = value;
  // An old empty list says nothing anymore: wait for a new one.
  if (failing && totalCount == 0) hasData = false;
  refresh();
}

void listScreenSetStale(bool value) {
  if (value == stale) return;  // Called every loop by the firmware
  stale = value;
  refresh();
}

void listScreenScrollToTop() {
  if (view == nullptr) return;
  lv_obj_scroll_to_y(view, 0, LV_ANIM_OFF);
  updateArc();
  updateScrollDir();
}

void listOnSelect(ListSelectFn fn) { selectFn = fn; }
