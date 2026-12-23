#pragma once

#include <lvgl.h>

#include <string>

// Content for the setup portal: a QR code to join the access point, the
// network name and password as text for phones that cannot scan, and the
// address of the setup page, for phones that do not open it by themselves.
// Draws into parent, normally navStatusLayer().
void showSetupScreen(lv_obj_t* parent, const std::string& apName,
                     const std::string& password, const std::string& address);
