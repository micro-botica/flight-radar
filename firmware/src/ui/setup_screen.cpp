#include "setup_screen.h"

#include <lvgl.h>

#include "../setup/portal_core.h"

namespace {

lv_obj_t* addLine(lv_obj_t* screen, const lv_font_t* font, lv_color_t color, int y) {
  lv_obj_t* label = lv_label_create(screen);
  lv_obj_set_style_text_color(label, color, 0);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  return label;
}

}  // namespace

void showSetupScreen(lv_obj_t* screen, const std::string& apName,
                     const std::string& password, const std::string& address) {
  lv_obj_clean(screen);
  lv_obj_set_style_bg_color(screen, lv_color_black(), 0);

  // Top to bottom on the round 480 px screen: title, QR code, network name,
  // password and address. Every line stays well inside the round edge. The
  // white border of the QR code is drawn outside its 210 px, so the code
  // takes y = 70..298 and the network name starts below that.
  lv_obj_t* title = addLine(screen, &lv_font_montserrat_20, lv_color_hex(0x00FF66), 46);
  lv_label_set_text(title, "Set up with your phone");

  std::string payload = portal::wifiQrPayload(apName, password);
  // White background with a quiet zone so phone cameras read it reliably.
  lv_obj_t* qr = lv_qrcode_create(screen, 210, lv_color_black(), lv_color_white());
  lv_qrcode_update(qr, payload.c_str(), payload.size());
  lv_obj_set_style_border_color(qr, lv_color_white(), 0);
  lv_obj_set_style_border_width(qr, 8, 0);
  lv_obj_align(qr, LV_ALIGN_TOP_MID, 0, 78);

  lv_obj_t* name = addLine(screen, &lv_font_montserrat_28, lv_color_white(), 310);
  lv_label_set_text_fmt(name, "Wi-Fi: %s", apName.c_str());

  // For phones that cannot scan the QR code: type the password by hand.
  lv_obj_t* pass = addLine(screen, &lv_font_montserrat_28, lv_color_white(), 346);
  lv_label_set_text_fmt(pass, "Password: %s",
                        portal::displayPassword(password).c_str());

  lv_obj_t* hint = addLine(screen, &lv_font_montserrat_20, lv_color_hex(0xAAAAAA), 390);
  lv_label_set_text_fmt(hint, "Then open %s", address.c_str());
}
