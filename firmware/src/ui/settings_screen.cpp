#include "settings_screen.h"

#include <stdint.h>

#include "lv_util.h"
#include "navigation.h"
#include "profile_qr.h"
#include "theme.h"
#include "version_page.h"

static_assert(kSettingsRowX * 2 + kSettingsRowWidth == theme::kScreenSize,
              "the settings rows must be centered");
static_assert(2 * theme::kMinTouchSize + kSettingsNamePillWidth + 2 * 10 == kSettingsRowWidth,
              "arrows and name pill must fill the profile row");
static_assert(2 * theme::kMinTouchSize + kSettingsBarWidth + 2 * 12 == kSettingsRowWidth,
              "minus, bar and plus must fill the brightness row");

namespace {

using ui::setHidden;
using ui::setText;
using ui::setTextColor;

// The glyph a round button draws: no font has these, so they are lines.
enum class Glyph { Left, Right, Minus, Plus, QrCode, Info };

SettingsDraft draft;
SettingsLoadFn loadFn = nullptr;
SettingsDoneFn doneFn = nullptr;
SettingsBrightnessFn brightnessFn = nullptr;

lv_obj_t* counterLabel = nullptr;
lv_obj_t* prevButton = nullptr;
lv_obj_t* nextButton = nullptr;
lv_obj_t* nameLabel = nullptr;
lv_obj_t* rangeBox = nullptr;
lv_obj_t* rangePills[kRadarRangeCount] = {};
lv_obj_t* rangeLabels[kRadarRangeCount] = {};
lv_obj_t* brightnessLabel = nullptr;
lv_obj_t* barFill = nullptr;
lv_obj_t* toggleTrack = nullptr;
lv_obj_t* toggleKnob = nullptr;

void* intData(int value) { return reinterpret_cast<void*>(static_cast<intptr_t>(value)); }
int intOf(lv_event_t* e) {
  return static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
}

lv_obj_t* createLabel(lv_obj_t* parent, const lv_font_t* font, uint32_t rgb) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, theme::color(rgb), 0);
  lv_label_set_text(label, "");
  return label;
}

// A plain box without the default theme styles.
lv_obj_t* createBox(lv_obj_t* parent, int w, int h, int radius, uint32_t rgb) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, w, h);
  lv_obj_set_style_radius(box, radius, 0);
  lv_obj_set_style_bg_color(box, theme::color(rgb), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  return box;
}

// A small QR code, 20 x 20 px: three corner blocks and a few modules.
void drawQrGlyph(lv_draw_ctx_t* ctx, lv_coord_t cx, lv_coord_t cy) {
  auto box = [&](int x, int y, int size, bool filled) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = theme::color(theme::kTextWhite);
    dsc.bg_opa = filled ? LV_OPA_COVER : LV_OPA_TRANSP;
    dsc.border_color = theme::color(theme::kTextWhite);
    dsc.border_width = filled ? 0 : 2;
    const lv_area_t area = {static_cast<lv_coord_t>(cx - 10 + x),
                            static_cast<lv_coord_t>(cy - 10 + y),
                            static_cast<lv_coord_t>(cx - 10 + x + size - 1),
                            static_cast<lv_coord_t>(cy - 10 + y + size - 1)};
    lv_draw_rect(ctx, &dsc, &area);
  };
  box(0, 0, 9, false);
  box(11, 0, 9, false);
  box(0, 11, 9, false);
  box(11, 11, 3, true);
  box(17, 11, 3, true);
  box(14, 14, 3, true);
  box(11, 17, 3, true);
  box(17, 17, 3, true);
}

// Chevron, minus, plus or "i" in white, 2 px lines, in the middle of the button.
void onDrawGlyph(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  const Glyph glyph = static_cast<Glyph>(intOf(e));
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  const lv_coord_t cx = (a.x1 + a.x2 + 1) / 2;
  const lv_coord_t cy = (a.y1 + a.y2 + 1) / 2;
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = theme::color(theme::kTextWhite);
  dsc.width = 2;
  dsc.round_start = 1;
  dsc.round_end = 1;
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  auto line = [&](int x1, int y1, int x2, int y2) {
    const lv_point_t p1 = {static_cast<lv_coord_t>(cx + x1), static_cast<lv_coord_t>(cy + y1)};
    const lv_point_t p2 = {static_cast<lv_coord_t>(cx + x2), static_cast<lv_coord_t>(cy + y2)};
    lv_draw_line(ctx, &dsc, &p1, &p2);
  };
  constexpr int kChevron = 5;  // Half the height of the chevron
  constexpr int kSign = 7;     // Half the length of the minus and plus lines
  switch (glyph) {
    case Glyph::Left:
      line(2, -kChevron, -3, 0);
      line(-3, 0, 2, kChevron);
      break;
    case Glyph::Right:
      line(-2, -kChevron, 3, 0);
      line(3, 0, -2, kChevron);
      break;
    case Glyph::Plus:
      line(0, -kSign, 0, kSign);
      line(-kSign, 0, kSign, 0);
      break;
    case Glyph::Minus:
      line(-kSign, 0, kSign, 0);
      break;
    case Glyph::QrCode: drawQrGlyph(ctx, cx, cy); break;
    case Glyph::Info:
      dsc.width = 3;
      line(0, -8, 0, -7);
      line(0, -2, 0, 8);
      break;
  }
}

// Round 48 px button in Vlak with a drawn glyph.
lv_obj_t* createRoundButton(lv_obj_t* parent, int x, int y, Glyph glyph, lv_event_cb_t onClick) {
  lv_obj_t* button = createBox(parent, theme::kMinTouchSize, theme::kMinTouchSize,
                               LV_RADIUS_CIRCLE, theme::kSurface);
  lv_obj_set_pos(button, x, y);
  lv_obj_set_style_bg_color(button, theme::color(theme::kSurface2), LV_STATE_PRESSED);
  lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(button, onClick, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(button, onDrawGlyph, LV_EVENT_DRAW_MAIN_END,
                      intData(static_cast<int>(glyph)));
  return button;
}

// Puts the draft on the screen, touching only what changed.
void refresh() {
  if (nameLabel == nullptr) return;
  const bool hasProfile = draft.profileCount > 0 && draft.activeProfile >= 0 &&
                          draft.activeProfile < draft.profileCount;
  char text[24];
  settingsProfileCounter(draft.activeProfile, draft.profileCount, text, sizeof(text));
  setText(counterLabel, text);
  setText(nameLabel, hasProfile ? draft.names[draft.activeProfile] : "Geen profiel");
  setTextColor(nameLabel, theme::color(hasProfile ? theme::kTextWhite : theme::kMuted));
  setHidden(prevButton, draft.profileCount < 2);
  setHidden(nextButton, draft.profileCount < 2);

  // Without a profile there is no range to choose: the row is dimmed.
  const int rangeKm = hasProfile ? draft.rangeKm[draft.activeProfile] : kRadarDefaultRangeKm;
  const int selected = settingsRangeIndex(rangeKm);
  const lv_opa_t rangeOpa = hasProfile ? LV_OPA_COVER : LV_OPA_50;
  if (lv_obj_get_style_opa(rangeBox, LV_PART_MAIN) != rangeOpa) {
    lv_obj_set_style_opa(rangeBox, rangeOpa, 0);
  }
  for (int i = 0; i < kRadarRangeCount; i++) {
    const bool on = i == selected;
    const lv_opa_t opa = on ? LV_OPA_COVER : LV_OPA_TRANSP;
    if (lv_obj_get_style_bg_opa(rangePills[i], LV_PART_MAIN) != opa) {
      lv_obj_set_style_bg_opa(rangePills[i], opa, 0);
    }
    setTextColor(rangeLabels[i], theme::color(on ? theme::kBackground : theme::kText));
  }

  settingsBrightnessText(draft.device.brightness, text, sizeof(text));
  setText(brightnessLabel, text);
  const int fill = settingsBarFill(draft.device.brightness, kSettingsBarWidth);
  if (lv_obj_get_style_width(barFill, LV_PART_MAIN) != fill) lv_obj_set_width(barFill, fill);

  const bool night = draft.device.nightAuto;
  const lv_color_t track = theme::color(night ? theme::kAccent : theme::kLineStrong);
  if (lv_obj_get_style_bg_color(toggleTrack, LV_PART_MAIN).full != track.full) {
    lv_obj_set_style_bg_color(toggleTrack, track, 0);
  }
  const int pad = (kSettingsToggleHeight - kSettingsToggleKnob) / 2;
  const int knobX = night ? kSettingsToggleWidth - pad - kSettingsToggleKnob : pad;
  if (lv_obj_get_style_x(toggleKnob, LV_PART_MAIN) != knobX) lv_obj_set_x(toggleKnob, knobX);
}

void onPrevClicked(lv_event_t*) {
  draft.activeProfile = settingsCycleProfile(draft.activeProfile, draft.profileCount, -1);
  refresh();
}

void onNextClicked(lv_event_t*) {
  draft.activeProfile = settingsCycleProfile(draft.activeProfile, draft.profileCount, 1);
  refresh();
}

void onRangeClicked(lv_event_t* e) {
  if (draft.activeProfile < 0 || draft.activeProfile >= draft.profileCount) return;
  const int i = intOf(e);
  if (i < 0 || i >= kRadarRangeCount) return;
  draft.rangeKm[draft.activeProfile] = kRadarRangesKm[i];
  refresh();
}

void changeBrightness(int direction) {
  const int next = brightnessStep(draft.device.brightness, direction);
  if (next == draft.device.brightness) return;
  draft.device.brightness = next;
  if (brightnessFn != nullptr) brightnessFn(next);
  refresh();
}

void onMinusClicked(lv_event_t*) { changeBrightness(-1); }
void onPlusClicked(lv_event_t*) { changeBrightness(1); }

void onNightClicked(lv_event_t*) {
  draft.device.nightAuto = !draft.device.nightAuto;
  refresh();
}

void onDoneClicked(lv_event_t*) { navCloseSettings(); }
void onPhoneClicked(lv_event_t*) { profileQrOpen(); }
void onInfoClicked(lv_event_t*) { versionPageOpen(); }

void createProfileRow(lv_obj_t* screen) {
  lv_obj_t* label = createLabel(screen, theme::kFontSmall, theme::kMuted);
  lv_label_set_text(label, "Locatieprofiel");
  lv_obj_set_pos(label, kSettingsRowX, kSettingsProfileLabelY);
  counterLabel = createLabel(screen, theme::kFontSmall, theme::kText2);
  lv_obj_align(counterLabel, LV_ALIGN_TOP_RIGHT, -kSettingsRowX, kSettingsProfileLabelY);

  prevButton = createRoundButton(screen, kSettingsRowX, kSettingsProfileY, Glyph::Left,
                                 onPrevClicked);
  nextButton = createRoundButton(screen, kSettingsRowX + kSettingsRowWidth - theme::kMinTouchSize,
                                 kSettingsProfileY, Glyph::Right, onNextClicked);

  lv_obj_t* pill = createBox(screen, kSettingsNamePillWidth, theme::kButtonHeight,
                             theme::kButtonRadius, theme::kAccentSurface);
  lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, kSettingsProfileY);
  lv_obj_set_style_border_color(pill, theme::color(theme::kAccent), 0);
  lv_obj_set_style_border_width(pill, 2, 0);
  nameLabel = createLabel(pill, theme::kFontCallsign, theme::kTextWhite);
  lv_obj_set_width(nameLabel, kSettingsNamePillWidth - 2 * 12);
  lv_label_set_long_mode(nameLabel, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(nameLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(nameLabel);
}

// Three choices in one dark pill; the chosen one gets a light pill.
void createRangeRow(lv_obj_t* screen) {
  lv_obj_t* label = createLabel(screen, theme::kFontSmall, theme::kMuted);
  lv_label_set_text(label, "Bereik");
  lv_obj_set_pos(label, kSettingsRowX, kSettingsRangeLabelY);

  rangeBox = createBox(screen, kSettingsRowWidth, theme::kButtonHeight, theme::kButtonRadius,
                       theme::kSurface);
  lv_obj_set_pos(rangeBox, kSettingsRowX, kSettingsRangeY);
  int x = 0;
  for (int i = 0; i < kRadarRangeCount; i++) {
    // Equal parts; the last one takes what is left after rounding.
    const int w = i == kRadarRangeCount - 1 ? kSettingsRowWidth - x
                                            : kSettingsRowWidth / kRadarRangeCount;
    lv_obj_t* button = lv_obj_create(rangeBox);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, w, theme::kButtonHeight);
    lv_obj_set_pos(button, x, 0);
    lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, onRangeClicked, LV_EVENT_CLICKED, intData(i));
    x += w;

    lv_obj_t* pill = createBox(button, kSettingsRangePillWidth, kSettingsRangePillHeight,
                               kSettingsRangePillHeight / 2, theme::kText);
    lv_obj_set_style_bg_opa(pill, LV_OPA_TRANSP, 0);
    lv_obj_center(pill);
    rangePills[i] = pill;

    lv_obj_t* text = createLabel(pill, theme::kFontButton, theme::kText);
    lv_label_set_text_fmt(text, "%d km", kRadarRangesKm[i]);
    lv_obj_center(text);
    rangeLabels[i] = text;
  }
}

void createBrightnessRow(lv_obj_t* screen) {
  lv_obj_t* label = createLabel(screen, theme::kFontSmall, theme::kMuted);
  lv_label_set_text(label, "Helderheid");
  lv_obj_set_pos(label, kSettingsRowX, kSettingsBrightnessLabelY);
  brightnessLabel = createLabel(screen, theme::kFontSmall, theme::kText2);
  lv_obj_align(brightnessLabel, LV_ALIGN_TOP_RIGHT, -kSettingsRowX, kSettingsBrightnessLabelY);

  createRoundButton(screen, kSettingsRowX, kSettingsBrightnessY, Glyph::Minus, onMinusClicked);
  createRoundButton(screen, kSettingsRowX + kSettingsRowWidth - theme::kMinTouchSize,
                    kSettingsBrightnessY, Glyph::Plus, onPlusClicked);

  lv_obj_t* track = createBox(screen, kSettingsBarWidth, kSettingsBarHeight,
                              kSettingsBarHeight / 2, theme::kLine);
  lv_obj_align(track, LV_ALIGN_TOP_MID, 0,
               kSettingsBrightnessY + (theme::kButtonHeight - kSettingsBarHeight) / 2);
  barFill = createBox(track, 0, kSettingsBarHeight, kSettingsBarHeight / 2, theme::kAccent);
}

// The whole row is the touch target; the switch on the right shows the state.
void createNightRow(lv_obj_t* screen) {
  lv_obj_t* row = lv_obj_create(screen);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, kSettingsRowWidth, theme::kButtonHeight);
  lv_obj_set_pos(row, kSettingsRowX, kSettingsNightY);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(row, onNightClicked, LV_EVENT_CLICKED, nullptr);

  lv_obj_t* title = createLabel(row, theme::kFontCallsign, theme::kText);
  lv_label_set_text(title, "Nachtmodus");
  lv_obj_set_pos(title, 0, 4);
  lv_obj_t* hours = createLabel(row, theme::kFontSmall, theme::kMuted);
  char text[32];
  settingsNightText(text, sizeof(text));
  lv_label_set_text(hours, text);
  lv_obj_set_pos(hours, 0, 26);

  toggleTrack = createBox(row, kSettingsToggleWidth, kSettingsToggleHeight,
                          kSettingsToggleHeight / 2, theme::kLineStrong);
  lv_obj_align(toggleTrack, LV_ALIGN_RIGHT_MID, 0, 0);
  toggleKnob = createBox(toggleTrack, kSettingsToggleKnob, kSettingsToggleKnob, LV_RADIUS_CIRCLE,
                         theme::kTextWhite);
  lv_obj_set_pos(toggleKnob, (kSettingsToggleHeight - kSettingsToggleKnob) / 2,
                 (kSettingsToggleHeight - kSettingsToggleKnob) / 2);
}

void createDoneButton(lv_obj_t* screen) {
  lv_obj_t* button = createBox(screen, kSettingsDoneWidth, theme::kButtonHeight,
                               theme::kButtonRadius, theme::kAccent);
  lv_obj_align(button, LV_ALIGN_TOP_MID, 0, kSettingsDoneY);
  lv_obj_set_style_bg_opa(button, LV_OPA_80, LV_STATE_PRESSED);
  lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(button, onDoneClicked, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* text = createLabel(button, theme::kFontButton, theme::kTextOnAccent);
  lv_label_set_text(text, "Gereed");
  lv_obj_center(text);
}

}  // namespace

void settingsScreenCreate(lv_obj_t* screen) {
  lv_obj_t* title = createLabel(screen, theme::kFontScreenTitle, theme::kTextWhite);
  lv_label_set_text(title, "Instellingen");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, kSettingsTitleY);

  createProfileRow(screen);
  createRangeRow(screen);
  createBrightnessRow(screen);
  createNightRow(screen);
  createDoneButton(screen);
  createRoundButton(screen, kSettingsPhoneX, kSettingsDoneY, Glyph::QrCode, onPhoneClicked);
  createRoundButton(screen, kSettingsInfoX, kSettingsDoneY, Glyph::Info, onInfoClicked);
  // Last: these pages cover everything above.
  profileQrCreate(screen);
  versionPageCreate(screen);
  refresh();
}

void settingsScreenOnLoad(SettingsLoadFn fn) { loadFn = fn; }
void settingsScreenOnDone(SettingsDoneFn fn) { doneFn = fn; }
void settingsScreenOnBrightness(SettingsBrightnessFn fn) { brightnessFn = fn; }

void settingsScreenOpen() {
  draft = SettingsDraft();
  if (loadFn != nullptr) loadFn(draft);
  // Never trust stored values blindly: keep everything inside what the
  // screen can show.
  if (draft.profileCount < 0) draft.profileCount = 0;
  if (draft.profileCount > kSettingsMaxProfiles) draft.profileCount = kSettingsMaxProfiles;
  if (draft.activeProfile < 0 || draft.activeProfile >= draft.profileCount) {
    draft.activeProfile = draft.profileCount > 0 ? 0 : -1;
  }
  for (int i = 0; i < draft.profileCount; i++) {
    draft.rangeKm[i] = settingsValidRange(draft.rangeKm[i]);
  }
  draft.device.brightness = brightnessClamp(draft.device.brightness);
  refresh();
}

void settingsScreenClose() {
  profileQrClose();
  versionPageClose();
  if (doneFn != nullptr) doneFn(draft);
}
