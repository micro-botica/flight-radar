#include "profile_qr.h"

#include <string.h>

#include "lv_util.h"
#include "profile_link_logic.h"
#include "settings_logic.h"
#include "theme.h"

namespace {

lv_obj_t* page = nullptr;
lv_obj_t* panel = nullptr;
lv_obj_t* code = nullptr;  // Only exists while the page is open
lv_obj_t* noWifi = nullptr;
char url[kProfileUrlSize] = "";

lv_obj_t* createLine(const lv_font_t* font, uint32_t rgb, int y, const char* text) {
  lv_obj_t* label = lv_label_create(page);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, theme::color(rgb), 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(label, text);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  return label;
}

void deleteCode() {
  if (code != nullptr) lv_obj_del(code);
  code = nullptr;
}

// Draws the code for the current link, or the text for no Wi-Fi.
void refresh() {
  deleteCode();
  const bool has = url[0] != '\0';
  ui::setHidden(panel, !has);
  ui::setHidden(noWifi, has);
  if (!has) return;
  code = lv_qrcode_create(panel, kProfileQrSize, theme::color(theme::kBackground),
                          theme::color(theme::kTextWhite));
  lv_qrcode_update(code, url, strlen(url));
  lv_obj_center(code);
}

void onBackClicked(lv_event_t*) { profileQrClose(); }

}  // namespace

void profileQrCreate(lv_obj_t* settingsScreen) {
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

  createLine(theme::kFontScreenTitle, theme::kTextWhite, kProfileQrTitleY,
             "Profielen op je telefoon");

  panel = lv_obj_create(page);
  lv_obj_remove_style_all(panel);
  lv_obj_set_size(panel, kProfileQrPanelSize, kProfileQrPanelSize);
  lv_obj_set_style_radius(panel, kProfileQrPanelRadius, 0);
  lv_obj_set_style_bg_color(panel, theme::color(theme::kTextWhite), 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_clear_flag(panel, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, kProfileQrPanelY);

  noWifi = createLine(theme::kFontCallsign, theme::kText2,
                      kProfileQrPanelY + kProfileQrPanelSize / 2 - 24,
                      "Nog geen wifi.\nDe code komt vanzelf.");

  createLine(theme::kFontSmall, theme::kMuted, kProfileQrOrY, "of open in je browser");
  createLine(theme::kFontTitle, theme::kAccent, kProfileQrNameY, kProfilePageName);
  createLine(theme::kFontSmall, theme::kText2, kProfileQrWifiY,
             "Je telefoon moet op dezelfde wifi zitten");
  createLine(theme::kFontSmall, theme::kMuted, kProfileQrPinY,
             "Pincode zien: houd de klok ingedrukt");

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

void profileQrOpen() {
  if (page == nullptr) return;
  refresh();
  ui::setHidden(page, false);
}

void profileQrClose() {
  if (page == nullptr) return;
  ui::setHidden(page, true);
  deleteCode();
}

void profileQrSetAddress(const char* address) {
  char next[kProfileUrlSize];
  profileLinkUrl(address, next, sizeof(next));
  if (strcmp(next, url) == 0) return;
  memcpy(url, next, sizeof(url));
  if (page != nullptr && !lv_obj_has_flag(page, LV_OBJ_FLAG_HIDDEN)) refresh();
}
