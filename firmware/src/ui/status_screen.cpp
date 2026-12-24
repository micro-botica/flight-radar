#include "status_screen.h"

#include <string.h>

#include "icons.h"
#include "navigation.h"
#include "setup_screen.h"
#include "theme.h"

namespace {

StatusKind shown = StatusKind::None;
void (*retryCallback)() = nullptr;
void (*setupCallback)() = nullptr;

// Labels of the current screen that change while it is shown.
lv_obj_t* spinner = nullptr;
lv_obj_t* networkLabel = nullptr;
lv_obj_t* attemptLabel = nullptr;
lv_obj_t* explainLabel = nullptr;
lv_obj_t* footerLabel = nullptr;
lv_obj_t* progressArc = nullptr;
lv_obj_t* percentLabel = nullptr;

// Sets the label text only when it changed, so LVGL redraws nothing otherwise.
void setText(lv_obj_t* label, const std::string& text) {
  if (label != nullptr && strcmp(lv_label_get_text(label), text.c_str()) != 0) {
    lv_label_set_text(label, text.c_str());
  }
}

lv_obj_t* createLabel(lv_obj_t* parent, const lv_font_t* font, uint32_t rgb, int y) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, theme::color(rgb), 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(label, "");
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  return label;
}

// Centered label that wraps within `width` px.
lv_obj_t* createTextBlock(lv_obj_t* parent, const lv_font_t* font, uint32_t rgb, int y,
                          int width) {
  lv_obj_t* label = createLabel(parent, font, rgb, y);
  lv_obj_set_width(label, width);
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_line_space(label, theme::kStatusLineSpace, 0);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  return label;
}

void placeIcon(lv_obj_t* parent, WifiIcon icon, int y) {
  lv_obj_t* obj = iconWifiCreate(parent, theme::kStatusIconSize, icon);
  lv_obj_align(obj, LV_ALIGN_TOP_MID, 0, y);
}

// Turns the arc: moving both ends only redraws the small pieces that change,
// not the whole ring.
void spin(void* obj, int32_t angle) {
  const uint16_t start = static_cast<uint16_t>(angle);
  const uint16_t end = static_cast<uint16_t>((angle + theme::kStatusSpinnerSweep) % 360);
  lv_arc_set_angles(static_cast<lv_obj_t*>(obj), start, end);
}

// The ring at the edge, in Vlak 2 with a piece in Accent.
lv_obj_t* createRing(lv_obj_t* parent, int sweep) {
  lv_obj_t* ring = lv_arc_create(parent);
  lv_obj_remove_style_all(ring);
  const int size = 2 * theme::kStatusSpinnerRadius + theme::kStatusSpinnerWidth;
  lv_obj_set_size(ring, size, size);
  lv_obj_center(ring);
  lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);
  lv_arc_set_rotation(ring, 270);  // 0 at the top
  lv_arc_set_bg_angles(ring, 0, 360);
  lv_arc_set_angles(ring, 0, sweep);
  lv_obj_set_style_arc_width(ring, theme::kStatusSpinnerWidth, LV_PART_MAIN);
  lv_obj_set_style_arc_color(ring, theme::color(theme::kSurface2), LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(ring, false, LV_PART_MAIN);
  lv_obj_set_style_arc_width(ring, theme::kStatusSpinnerWidth, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(ring, theme::color(theme::kAccent), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(ring, true, LV_PART_INDICATOR);
  return ring;
}

void createSpinner(lv_obj_t* parent) {
  spinner = createRing(parent, theme::kStatusSpinnerSweep);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, spinner);
  lv_anim_set_exec_cb(&a, spin);
  lv_anim_set_values(&a, 0, 359);
  lv_anim_set_time(&a, theme::kStatusSpinnerTurnMs);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_start(&a);
}

void buildConnecting(lv_obj_t* layer) {
  createSpinner(layer);
  placeIcon(layer, WifiIcon::Connecting, theme::kConnectingIconY);
  lv_obj_t* title =
      createLabel(layer, theme::kFontTitle, theme::kTextWhite, theme::kConnectingTitleY);
  lv_label_set_text(title, "Verbinden met wifi");
  networkLabel =
      createLabel(layer, theme::kFontCallsign, theme::kText2, theme::kConnectingNetworkY);
  lv_obj_t* help = createTextBlock(layer, theme::kFontSmall, theme::kMuted,
                                   theme::kConnectingHelpY, theme::kConnectingHelpWidth);
  lv_label_set_text(help, "Dit duurt meestal een paar seconden");
  attemptLabel = createLabel(layer, theme::kFontSmall, theme::kMuted, theme::kConnectingAttemptY);
}

// Same places as "Verbinden met wifi". The ring stands still and fills up.
void buildUpdating(lv_obj_t* layer) {
  progressArc = createRing(layer, 0);
  placeIcon(layer, WifiIcon::Connecting, theme::kConnectingIconY);
  lv_obj_t* title =
      createLabel(layer, theme::kFontTitle, theme::kTextWhite, theme::kConnectingTitleY);
  lv_label_set_text(title, "Nieuwe versie installeren");
  percentLabel =
      createLabel(layer, theme::kFontCallsign, theme::kText2, theme::kConnectingNetworkY);
  lv_obj_t* help = createTextBlock(layer, theme::kFontSmall, theme::kMuted,
                                   theme::kConnectingHelpY, theme::kConnectingHelpWidth);
  lv_label_set_text(help, "Laat de stekker erin. Het scherm start straks vanzelf opnieuw.");
}

void onRetry(lv_event_t*) {
  if (retryCallback != nullptr) retryCallback();
}

void onSetup(lv_event_t*) {
  if (setupCallback != nullptr) setupCallback();
}

lv_obj_t* createButton(lv_obj_t* parent, const char* text, bool primary, int x,
                       lv_event_cb_t onClick) {
  lv_obj_t* button = lv_obj_create(parent);
  lv_obj_remove_style_all(button);
  lv_obj_set_size(button, theme::kNoWifiButtonWidth, theme::kButtonHeight);
  lv_obj_set_style_radius(button, theme::kButtonRadius, 0);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
  if (primary) {
    lv_obj_set_style_bg_color(button, theme::color(theme::kAccent), 0);
    lv_obj_set_style_bg_color(button, theme::color(theme::kText2), LV_STATE_PRESSED);
  } else {
    lv_obj_set_style_bg_color(button, theme::color(theme::kSurface), 0);
    lv_obj_set_style_bg_color(button, theme::color(theme::kSurface2), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, theme::color(theme::kLineStrong), 0);
  }
  lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(button, LV_ALIGN_TOP_MID, x, theme::kNoWifiButtonsY);
  lv_obj_add_event_cb(button, onClick, LV_EVENT_CLICKED, nullptr);

  lv_obj_t* label = lv_label_create(button);
  lv_obj_set_style_text_font(label, theme::kFontButton, 0);
  lv_obj_set_style_text_color(
      label, theme::color(primary ? theme::kTextOnAccent : theme::kText), 0);
  lv_label_set_text(label, text);
  lv_obj_center(label);
  return button;
}

void buildNoWifi(lv_obj_t* layer) {
  lv_obj_t* ring = lv_obj_create(layer);
  lv_obj_remove_style_all(ring);
  lv_obj_set_size(ring, 2 * theme::kNoWifiRingRadius, 2 * theme::kNoWifiRingRadius);
  lv_obj_center(ring);
  lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(ring, 1, 0);
  lv_obj_set_style_border_color(ring, theme::color(theme::kLine), 0);
  lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);

  placeIcon(layer, WifiIcon::Off, theme::kNoWifiIconY);
  lv_obj_t* title = createLabel(layer, theme::kFontTitle, theme::kTextWhite, theme::kNoWifiTitleY);
  lv_label_set_text(title, "Geen wifi");
  explainLabel = createTextBlock(layer, theme::kFontButton, theme::kText2, theme::kNoWifiTextY,
                                 theme::kNoWifiTextWidth);
  const int offset = (theme::kNoWifiButtonWidth + theme::kNoWifiButtonGap) / 2;
  createButton(layer, "Opnieuw", true, -offset, onRetry);
  createButton(layer, "Instellen", false, offset, onSetup);
  footerLabel = createLabel(layer, theme::kFontSmall, theme::kMuted, theme::kNoWifiFooterY);
}

void build(StatusKind kind, const std::string& apName, const std::string& password,
           const std::string& address) {
  lv_obj_t* layer = navStatusLayer();
  // Deleting the spinner also stops its animation (LVGL deletes animations
  // of a deleted object).
  lv_obj_clean(layer);
  spinner = networkLabel = attemptLabel = explainLabel = footerLabel = nullptr;
  progressArc = percentLabel = nullptr;
  lv_obj_set_style_bg_color(layer, theme::color(theme::kBackground), 0);
  switch (kind) {
    case StatusKind::None: break;
    case StatusKind::Setup: showSetupScreen(layer, apName, password, address); break;
    case StatusKind::Connecting: buildConnecting(layer); break;
    case StatusKind::NoWifi: buildNoWifi(layer); break;
    case StatusKind::Updating: buildUpdating(layer); break;
  }
}

}  // namespace

void statusScreenOnRetry(void (*callback)()) { retryCallback = callback; }

void statusScreenOnSetup(void (*callback)()) { setupCallback = callback; }

void statusScreenUpdate(const StatusView& view, const std::string& apName,
                        const std::string& password, const std::string& address) {
  if (view.kind != shown) {
    build(view.kind, apName, password, address);
    shown = view.kind;
    navShowStatus(view.kind != StatusKind::None);
  }
  switch (view.kind) {
    case StatusKind::Connecting:
      setText(networkLabel, statuslogic::connectingNetwork(view));
      setText(attemptLabel, statuslogic::attemptText(view));
      break;
    case StatusKind::NoWifi:
      setText(explainLabel, statuslogic::noWifiText(view));
      setText(footerLabel, statuslogic::lastConnectedText(view));
      break;
    case StatusKind::Updating:
      lv_arc_set_end_angle(progressArc, static_cast<uint16_t>(view.percent * 360 / 100));
      setText(percentLabel, statuslogic::percentText(view));
      break;
    default: break;
  }
}
