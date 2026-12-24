#include "navigation.h"

#include "clock_screen.h"
#include "detail_card.h"
#include "list_screen.h"
#include "radar_screen.h"
#include "settings_screen.h"
#include "theme.h"
#include "weather_screen.h"

namespace {

constexpr int kScreenCount = 5;
constexpr uint32_t kAnimMs = 250;

// Radar, clock and weather are pages: containers side by side on one LVGL
// screen (the pager), so a drag can show two of them at once. The list and
// settings are screens of their own, loaded with a slide animation.
lv_obj_t* pager = nullptr;
lv_obj_t* pages[kPageCount] = {};
lv_obj_t* screens[kScreenCount] = {};  // Pager for the pages, own screen otherwise
lv_obj_t* dotsRow = nullptr;
lv_obj_t* dots[kPageCount] = {};
lv_obj_t* pill = nullptr;  // White pill of the active page, slides between dots
lv_obj_t* statusLayer = nullptr;
Screen current = Screen::Radar;
Screen settingsFrom = Screen::Radar;  // Main screen the settings were opened from
bool night = false;

// Strip position (see navigation_logic.h) and the x each page was last given,
// so pages are only moved and redrawn when they really move.
int stripPos = 0;
lv_coord_t pageX[kPageCount] = {};
bool pageShown[kPageCount] = {};

// Finger tracking for the drag. The touch driver's read callback is wrapped,
// so every touch sample is seen before LVGL handles it.
lv_indev_t* pointer = nullptr;
void (*driverRead)(lv_indev_drv_t*, lv_indev_data_t*) = nullptr;
bool fingerDown = false;
DragAxis axis = DragAxis::Undecided;
lv_point_t pressPoint = {0, 0};
int dragStartPos = 0;
constexpr int kSampleCount = 8;
struct Sample {
  lv_coord_t x;
  uint32_t ms;
};
Sample samples[kSampleCount] = {};
int sampleNext = 0;
int sampleCount = 0;

lv_obj_t* screenObj(Screen s) { return screens[static_cast<int>(s)]; }

// Moves the strip: each page is placed at its offset from the strip position.
// Pages that are fully off the display are hidden, so they cost nothing.
void setStripPos(int pos) {
  stripPos = pos;
  for (int i = 0; i < kPageCount; i++) {
    const int x = navPagePos(i) - pos;
    const bool shown = x > -kPageWidth && x < kPageWidth;
    if (shown && pageX[i] != x) {
      lv_obj_set_x(pages[i], static_cast<lv_coord_t>(x));
      pageX[i] = static_cast<lv_coord_t>(x);
    }
    if (shown != pageShown[i]) {
      if (shown) {
        lv_obj_clear_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
      } else {
        lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
      }
      pageShown[i] = shown;
    }
  }
  lv_obj_set_x(pill, static_cast<lv_coord_t>(navPillCenter(pos, theme::kMinTouchSize) -
                                             theme::kPageDotActiveWidth / 2));
}

void settleExec(void*, int32_t pos) { setStripPos(static_cast<int>(pos)); }

// Slides the strip to the page of `current` in a short animation.
void settleStrip() {
  lv_anim_del(&stripPos, settleExec);
  if (navPageIndex(current) < 0) return;
  const int target = navPagePos(navPageIndex(current));
  if (target == stripPos) return;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, &stripPos);
  lv_anim_set_exec_cb(&a, settleExec);
  lv_anim_set_values(&a, stripPos, target);
  lv_anim_set_time(&a, static_cast<uint32_t>(navSettleMs(target - stripPos)));
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

void updateDots() {
  if (navPageIndex(current) < 0) {
    lv_obj_add_flag(dotsRow, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_clear_flag(dotsRow, LV_OBJ_FLAG_HIDDEN);
  }
}

// The dots and the pill in the day or night colors.
void colorDots() {
  for (lv_obj_t* dot : dots) {
    lv_obj_set_style_bg_color(
        dot, theme::color(night ? theme::kNightDotInactive : theme::kInactive), 0);
  }
  lv_obj_set_style_bg_color(
      pill, theme::color(night ? theme::kNightDotActive : theme::kTextWhite), 0);
}

lv_scr_load_anim_t animFor(Screen from, Screen to) {
  // Vertical moves: the new screen slides in from the side the finger moves from.
  if (to == Screen::List || from == Screen::Settings) return LV_SCR_LOAD_ANIM_MOVE_TOP;
  return LV_SCR_LOAD_ANIM_MOVE_BOTTOM;
}

// Dragging only works on the pages, when nothing covers them and no screen
// is sliding in or out.
bool canDrag() {
  return navPageIndex(current) >= 0 && lv_scr_act() == pager &&
         lv_obj_has_flag(statusLayer, LV_OBJ_FLAG_HIDDEN) &&
         lv_anim_get(pager, nullptr) == nullptr;
}

void addSample(lv_coord_t x) {
  samples[sampleNext] = {x, lv_tick_get()};
  sampleNext = (sampleNext + 1) % kSampleCount;
  if (sampleCount < kSampleCount) sampleCount++;
}

// Finger speed over the last kVelocityWindowMs, in pixels per second.
int releaseVelocity(lv_coord_t x) {
  const uint32_t now = lv_tick_get();
  int oldest = -1;
  for (int n = 1; n <= sampleCount; n++) {
    const int i = (sampleNext - n + kSampleCount) % kSampleCount;
    if (now - samples[i].ms > static_cast<uint32_t>(kVelocityWindowMs) && oldest >= 0) break;
    oldest = i;
  }
  if (oldest < 0) return 0;
  return navVelocity(x - samples[oldest].x, static_cast<int>(now - samples[oldest].ms));
}

// True when the pressed object belongs to the pages or the page dots. A press
// on something else on the top layer (status layer, a card on top) is not a
// page drag.
bool pressOnPages(lv_obj_t* pressed) {
  if (pressed == nullptr || lv_obj_get_screen(pressed) == pager) return true;
  for (lv_obj_t* o = pressed; o != nullptr; o = lv_obj_get_parent(o)) {
    if (o == dotsRow) return true;
  }
  return false;
}

void onPress(const lv_point_t& p) {
  fingerDown = true;
  axis = DragAxis::Undecided;
  pressPoint = p;
  sampleCount = 0;
  addSample(p.x);
  if (!canDrag()) {
    axis = DragAxis::Vertical;  // Not ours: leave this press to LVGL
    return;
  }
  // Catch the strip if it is still settling, so you can grab it again.
  lv_anim_del(&stripPos, settleExec);
  dragStartPos = stripPos;
}

void onMove(const lv_point_t& p) {
  addSample(p.x);
  if (axis == DragAxis::Undecided) {
    axis = navDragAxis(p.x - pressPoint.x, p.y - pressPoint.y);
    if (axis != DragAxis::Horizontal) {
      if (axis == DragAxis::Vertical) settleStrip();  // Let a caught strip settle
      return;
    }
    lv_obj_t* pressed = pointer->proc.types.pointer.act_obj;
    if (!pressOnPages(pressed)) {
      axis = DragAxis::Vertical;  // Not ours: leave this press to LVGL
      settleStrip();
      return;
    }
    // From now on the drag is ours: the pressed button or aircraft loses the
    // press (no click on release) and LVGL ignores the rest of this touch.
    if (pressed != nullptr) lv_event_send(pressed, LV_EVENT_PRESS_LOST, pointer);
    lv_indev_wait_release(pointer);
  }
  if (axis == DragAxis::Horizontal) setStripPos(navDragPos(dragStartPos, p.x - pressPoint.x));
}

void onRelease(const lv_point_t& p) {
  fingerDown = false;
  if (axis == DragAxis::Horizontal) {
    const int page = navReleasePage(navPageIndex(current), stripPos, releaseVelocity(p.x));
    current = navPageScreen(page, current);
  }
  // Also after a tap or up/down swipe that caught the strip mid-animation.
  if (lv_scr_act() == pager) settleStrip();
  axis = DragAxis::Undecided;
}

void readWithDrag(lv_indev_drv_t* drv, lv_indev_data_t* data) {
  driverRead(drv, data);
  const bool down = data->state == LV_INDEV_STATE_PRESSED;
  if (down && !fingerDown) {
    onPress(data->point);
  } else if (down) {
    onMove(data->point);
  } else if (fingerDown) {
    onRelease(data->point);
  }
}

void onGesture(lv_event_t*) {
  lv_indev_t* indev = lv_indev_get_act();
  if (indev == nullptr) return;
  Swipe swipe = Swipe::None;
  switch (lv_indev_get_gesture_dir(indev)) {
    case LV_DIR_TOP: swipe = Swipe::Up; break;
    case LV_DIR_BOTTOM: swipe = Swipe::Down; break;
    default: return;  // Left and right are drags, handled in readWithDrag()
  }
  // Ignore the rest of this press. Otherwise the same swipe continues on the
  // new screen and counts as a second gesture.
  lv_indev_wait_release(indev);
  const Screen target = navTarget(current, swipe);
  if (current == Screen::Settings && target != current) {
    navCloseSettings();
    return;
  }
  navGoTo(target);
}

void onDotClicked(lv_event_t* e) {
  const int index = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  navGoTo(navPageScreen(index, current));
}

lv_obj_t* createScreen() {
  lv_obj_t* scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, theme::color(theme::kBackground), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(scr, 0, 0);
  lv_obj_set_style_radius(scr, 0, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(scr, onGesture, LV_EVENT_GESTURE, nullptr);
  return scr;
}

// A page on the pager: display sized and transparent. It takes touches on its
// empty parts, so the clock sees a long press (its PIN), and passes the up and
// down swipes on to the pager.
lv_obj_t* createPage(int index) {
  lv_obj_t* page = lv_obj_create(pager);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, theme::kScreenSize, theme::kScreenSize);
  lv_obj_set_pos(page, 0, 0);
  lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(page, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
  pages[index] = page;
  return page;
}

lv_obj_t* createSettings() {
  lv_obj_t* scr = createScreen();
  settingsScreenCreate(scr);
  return scr;
}

void createScreens() {
  pager = createScreen();
  radarCreate(createPage(navPageIndex(Screen::Radar)));
  clockScreenCreate(createPage(navPageIndex(Screen::Clock)));
  weatherScreenCreate(createPage(navPageIndex(Screen::Weather)));
  screens[static_cast<int>(Screen::Radar)] = pager;
  screens[static_cast<int>(Screen::Clock)] = pager;
  screens[static_cast<int>(Screen::Weather)] = pager;

  lv_obj_t* list = createScreen();
  listScreenCreate(list);
  screens[static_cast<int>(Screen::List)] = list;
  screens[static_cast<int>(Screen::Settings)] = createSettings();
}

// Three grey dots with tap targets, and one white pill on top that slides
// between them with the strip (#188). The pill is drawn over the dot of the
// active page and hides it.
void createDots() {
  lv_obj_t* top = lv_layer_top();
  dotsRow = lv_obj_create(top);
  lv_obj_remove_style_all(dotsRow);
  lv_obj_set_size(dotsRow, kPageCount * theme::kMinTouchSize, theme::kMinTouchSize);
  lv_obj_set_pos(dotsRow, theme::kPageDotsX, theme::kPageDotsY);
  lv_obj_clear_flag(dotsRow, LV_OBJ_FLAG_CLICKABLE);

  for (int i = 0; i < kPageCount; i++) {
    lv_obj_t* target = lv_obj_create(dotsRow);
    lv_obj_remove_style_all(target);
    lv_obj_set_size(target, theme::kMinTouchSize, theme::kMinTouchSize);
    lv_obj_set_pos(target, i * theme::kMinTouchSize, 0);
    lv_obj_add_flag(target, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(target, onDotClicked, LV_EVENT_CLICKED,
                        reinterpret_cast<void*>(static_cast<intptr_t>(i)));

    lv_obj_t* dot = lv_obj_create(target);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, theme::kPageDotHeight, theme::kPageDotHeight);
    lv_obj_set_style_radius(dot, theme::kPageDotRadius, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(dot);
    dots[i] = dot;
  }

  pill = lv_obj_create(dotsRow);
  lv_obj_remove_style_all(pill);
  lv_obj_set_size(pill, theme::kPageDotActiveWidth, theme::kPageDotHeight);
  lv_obj_set_y(pill, (theme::kMinTouchSize - theme::kPageDotHeight) / 2);
  lv_obj_set_style_radius(pill, theme::kPageDotRadius, 0);
  lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
  lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE);
  colorDots();
}

// Wraps the read callback of the touch input, see readWithDrag().
void hookPointer() {
  for (lv_indev_t* in = lv_indev_get_next(nullptr); in != nullptr; in = lv_indev_get_next(in)) {
    if (in->driver->type != LV_INDEV_TYPE_POINTER) continue;
    pointer = in;
    driverRead = in->driver->read_cb;
    in->driver->read_cb = readWithDrag;
    return;
  }
}

}  // namespace

void navInit() {
  createScreens();
  createDots();

  // Detail card (#20): above the page dots, below the status layer. A tap on
  // the radar or in the list opens it.
  detailCardCreate(lv_layer_top());
  radarOnSelect(detailCardOpen);
  listOnSelect(detailCardOpen);

  // Created last so it covers the dots. Clickable, so it swallows touches.
  statusLayer = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(statusLayer);
  lv_obj_set_size(statusLayer, theme::kScreenSize, theme::kScreenSize);
  lv_obj_set_style_bg_color(statusLayer, theme::color(theme::kBackground), 0);
  lv_obj_set_style_bg_opa(statusLayer, LV_OPA_COVER, 0);
  lv_obj_add_flag(statusLayer, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(statusLayer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(statusLayer, LV_OBJ_FLAG_HIDDEN);

  hookPointer();

  current = Screen::Radar;
  setStripPos(navPagePos(0));
  lv_scr_load(pager);
  updateDots();
}

void navGoTo(Screen screen) {
  if (screen == current) return;
  const Screen from = current;
  const bool fromPage = navPageIndex(from) >= 0;
  const bool toPage = navPageIndex(screen) >= 0;
  // Settings start from the saved values and hand the result back when they
  // close, whichever way they are left.
  if (current == Screen::Settings) settingsScreenClose();
  if (screen == Screen::Settings) {
    settingsFrom = current;
    settingsScreenOpen();
  }
  current = screen;
  updateDots();
  if (fromPage && toPage) {
    settleStrip();  // Pages slide, the pill slides along
    return;
  }
  // To or from the list or settings: the strip stands still on its page.
  lv_anim_del(&stripPos, settleExec);
  setStripPos(navPagePos(navPageIndex(toPage ? screen : from)));
  if (screen == Screen::List) listScreenScrollToTop();  // Always open at the nearest
  lv_scr_load_anim(screenObj(screen), animFor(from, screen), kAnimMs, 0, false);
}

void navCloseSettings() { navGoTo(navAfterSettings(settingsFrom)); }

void navSetNight(bool on) {
  if (on == night) return;
  night = on;
  radarSetLabelMode(night ? RadarLabelMode::Night : RadarLabelMode::Day);
  colorDots();
}

Screen navCurrent() { return current; }

lv_obj_t* navStatusLayer() { return statusLayer; }

void navShowStatus(bool show) {
  if (show) {
    lv_obj_clear_flag(statusLayer, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(statusLayer, LV_OBJ_FLAG_HIDDEN);
  }
}
