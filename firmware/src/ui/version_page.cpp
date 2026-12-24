#include "version_page.h"

#include "lv_util.h"
#include "settings_logic.h"
#include "theme.h"
#include "version_logic.h"

namespace {

lv_obj_t* page = nullptr;
lv_obj_t* versionLabel = nullptr;
lv_obj_t* dateLabel = nullptr;
char version[kVersionTextSize] = "";
char date[kVersionTextSize] = "";

lv_obj_t* createLine(const lv_font_t* font, uint32_t rgb, int y, const char* text) {
  lv_obj_t* label = lv_label_create(page);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, theme::color(rgb), 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(label, text);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  return label;
}

// One line of a value; what does not fit ends in dots.
lv_obj_t* createValue(int y, const char* text) {
  lv_obj_t* label = createLine(theme::kFontTitle, theme::kTextWhite, y, text);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
  lv_obj_set_size(label, kVersionTextWidth, lv_font_get_line_height(theme::kFontTitle));
  return label;
}

void onBackClicked(lv_event_t*) { versionPageClose(); }

}  // namespace

void versionPageCreate(lv_obj_t* settingsScreen) {
  page = lv_obj_create(settingsScreen);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, theme::kScreenSize, theme::kScreenSize);
  lv_obj_set_pos(page, 0, 0);
  lv_obj_set_style_bg_color(page, theme::color(theme::kBackground), 0);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
  // Clickable, so no tap reaches the settings underneath. Swipes still bubble
  // up to the screen: up leaves the settings as always.
  lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);

  createLine(theme::kFontScreenTitle, theme::kTextWhite, kVersionTitleY, "Over deze radar");
  createLine(theme::kFontSmall, theme::kMuted, kVersionLabelY, "Versie");
  versionLabel = createValue(kVersionValueY, version);
  createLine(theme::kFontSmall, theme::kMuted, kVersionDateLabelY, "Gebouwd op");
  dateLabel = createValue(kVersionDateValueY, date);

  // At the place of "Gereed" on the settings screen.
  lv_obj_t* back = lv_obj_create(page);
  lv_obj_remove_style_all(back);
  lv_obj_set_size(back, kSettingsDoneWidth, theme::kButtonHeight);
  lv_obj_set_style_radius(back, theme::kButtonRadius, 0);
  lv_obj_set_style_bg_color(back, theme::color(theme::kAccent), 0);
  lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_opa(back, LV_OPA_80, LV_STATE_PRESSED);
  lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(back, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(back, LV_ALIGN_TOP_MID, 0, kSettingsDoneY);
  lv_obj_add_event_cb(back, onBackClicked, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* text = lv_label_create(back);
  lv_obj_set_style_text_font(text, theme::kFontButton, 0);
  lv_obj_set_style_text_color(text, theme::color(theme::kTextOnAccent), 0);
  lv_label_set_text(text, "Terug");
  lv_obj_center(text);

  lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
}

void versionPageOpen() {
  if (page != nullptr) ui::setHidden(page, false);
}

void versionPageClose() {
  if (page != nullptr) ui::setHidden(page, true);
}

void versionPageSet(const char* newVersion, const char* compilerDate) {
  versionText(newVersion, version, sizeof(version));
  versionDateText(compilerDate, date, sizeof(date));
  if (page == nullptr) return;
  lv_label_set_text(versionLabel, version);
  lv_label_set_text(dateLabel, date);
}
