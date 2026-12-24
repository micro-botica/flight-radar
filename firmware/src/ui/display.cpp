#include "display.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_timer.h>
#include <lvgl.h>
#include <string.h>

#include "scanout_logic.h"
#include "st7701_init.h"
#include "touch_feel.h"

namespace {

// I2C bus, shared by the I/O expander, touch controller, RTC and IMU.
constexpr int kPinI2cSda = 15;
constexpr int kPinI2cScl = 7;

// TCA9554 I/O expander. Bit numbers are 0 based (EXIO1 is bit 0).
constexpr uint8_t kExpanderAddress = 0x20;
constexpr int8_t kExpanderLcdReset = 0;  // EXIO1
constexpr int8_t kExpanderLcdCs = 2;     // EXIO3
constexpr int8_t kExpanderTouchReset = 1;  // EXIO2
constexpr uint8_t kExpanderRegOutput = 0x01;
constexpr uint8_t kExpanderRegConfig = 0x03;

// CST820 capacitive touch controller.
constexpr uint8_t kTouchAddress = 0x15;
constexpr uint8_t kTouchRegFingerCount = 0x02;  // Followed by X and Y.

// The ST7701S is configured over a 3-wire SPI bus: 9-bit words, the first
// bit tells command (0) from data (1). Clock and data are ESP32 pins, driven
// by the SPI hardware like the Waveshare reference code does; reset and chip
// select sit on the expander. The pixel data itself goes over the parallel
// RGB bus below.
constexpr int8_t kPinLcdSck = 2;
constexpr int8_t kPinLcdMosi = 1;
constexpr int kLcdSpiClockHz = 10 * 1000 * 1000;

// Pixel clock of the RGB bus. 12 MHz gives about 44 frames a second and
// leaves the PSRAM more room than 16 MHz (58 frames), see issue #173.
constexpr uint32_t kPixelClockHz = 12 * 1000 * 1000;

// RGB bus timing, in pixel clocks (horizontal) and lines (vertical).
constexpr uint32_t kHsyncPulse = 8;
constexpr uint32_t kHsyncBackPorch = 10;
constexpr uint32_t kHsyncFrontPorch = 50;
constexpr uint32_t kVsyncPulse = 3;
constexpr uint32_t kVsyncBackPorch = 8;
constexpr uint32_t kVsyncFrontPorch = 8;
constexpr int kLineClocks = kDisplayWidth + kHsyncPulse + kHsyncBackPorch + kHsyncFrontPorch;
constexpr int kFrameLines = kDisplayHeight + kVsyncPulse + kVsyncBackPorch + kVsyncFrontPorch;

// Scan-out timing for writing behind the panel (issue #205). The vsync
// interrupt comes at the start of the vertical blanking or at most the front
// porch earlier, so assuming all blanking lines before row 0 is on the safe
// side: a band is then written a little later than needed, never too early.
// The margin covers the moment the interrupt fires and the DMA reading ahead.
constexpr ScanoutTiming kScanoutDefault = {
    scanoutFrameUs(static_cast<uint32_t>(kLineClocks) * kFrameLines, kPixelClockHz), kFrameLines,
    kVsyncFrontPorch + kVsyncPulse + kVsyncBackPorch, 4};
// The first band of a redraw goes out without waiting if the panel passed
// it at most this long ago; otherwise it waits for the next frame.
constexpr uint32_t kScanoutSlackUs = 2000;

constexpr int kPinBacklight = 6;
constexpr int kBacklightChannel = 1;
constexpr int kBacklightFrequencyHz = 20000;
constexpr int kBacklightResolutionBits = 10;

// LVGL draw buffers: 20 lines of 480 pixels, two of them, kept in internal
// RAM. The panel reads its frame buffer from PSRAM all the time; buffers in
// PSRAM as well made every redraw a PSRAM to PSRAM copy, and the panel then
// got its pixels too late and the picture shifted sideways (issue #173).
constexpr uint32_t kDrawBufferLines = 20;
constexpr uint32_t kDrawBufferPixels = kDisplayWidth * kDrawBufferLines;

spi_device_handle_t lcdSpi = nullptr;
esp_lcd_panel_handle_t rgbPanel = nullptr;
uint16_t* frameBuffer = nullptr;

// Written by the vsync interrupt: when the latest frame started and how long
// the frame before it took (0 until two frames have been seen).
volatile uint32_t lastVsyncUs = 0;
volatile uint32_t measuredFrameUs = 0;
volatile bool vsyncSeen = false;

// The redraw LVGL is flushing: whether its first band went out, and the
// vsync time it is timed against.
bool redrawStarted = false;
uint32_t redrawReferenceUs = 0;

bool touchStarted = false;

lv_disp_draw_buf_t drawBuf;
lv_disp_drv_t dispDrv;
lv_indev_drv_t indevDrv;

// Reads one TCA9554 register, returns false on an I2C error.
bool expanderRead(uint8_t reg, uint8_t* value) {
  Wire.beginTransmission(kExpanderAddress);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(kExpanderAddress, static_cast<uint8_t>(1)) != 1) {
    return false;
  }
  *value = Wire.read();
  return true;
}

bool expanderWrite(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(kExpanderAddress);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// Sets one expander output bit high or low. Read-modify-write, so the other
// bits stay as they are.
bool expanderSetBit(int8_t bit, bool high) {
  uint8_t config = 0;
  uint8_t output = 0;
  if (!expanderRead(kExpanderRegConfig, &config) ||
      !expanderRead(kExpanderRegOutput, &output)) {
    return false;
  }
  const uint8_t mask = 1u << bit;
  output = high ? (output | mask) : (output & ~mask);
  bool ok = expanderWrite(kExpanderRegOutput, output);
  return expanderWrite(kExpanderRegConfig, config & ~mask) && ok;  // Output.
}

// Sends one 9-bit word to the ST7701S: a command or a data byte.
bool lcdSend(bool isData, uint8_t value) {
  spi_transaction_t t = {};
  t.cmd = isData ? 1 : 0;
  t.addr = value;
  return spi_device_polling_transmit(lcdSpi, &t) == ESP_OK;
}

// Sends the register setup in kSt7701InitOperations (Arduino_GFX batch
// format) to the panel. Needs the SPI device from lcdRunInit().
bool lcdSendInitOperations() {
  bool ok = true;
  const size_t len = sizeof(kSt7701InitOperations);
  for (size_t i = 0; i < len; i++) {
    switch (kSt7701InitOperations[i]) {
      case BEGIN_WRITE:
      case END_WRITE:
        break;
      case WRITE_COMMAND_8:
        ok = lcdSend(false, kSt7701InitOperations[++i]) && ok;
        break;
      case WRITE_C8_D8:
        ok = lcdSend(false, kSt7701InitOperations[++i]) && ok;
        ok = lcdSend(true, kSt7701InitOperations[++i]) && ok;
        break;
      case WRITE_C8_D16:
        ok = lcdSend(false, kSt7701InitOperations[++i]) && ok;
        ok = lcdSend(true, kSt7701InitOperations[++i]) && ok;
        ok = lcdSend(true, kSt7701InitOperations[++i]) && ok;
        break;
      case WRITE_BYTES: {
        const uint8_t n = kSt7701InitOperations[++i];
        for (uint8_t k = 0; k < n; k++) ok = lcdSend(true, kSt7701InitOperations[++i]) && ok;
        break;
      }
      case DELAY:
        delay(kSt7701InitOperations[++i]);
        break;
      default:
        Serial.printf("Display: unknown init operation %u\n", kSt7701InitOperations[i]);
        return false;
    }
  }
  return ok;
}

// Runs the panel register setup over the hardware SPI bus, then releases the
// bus again so GPIO 1 and 2 are free and a later displayInit() can retry.
// The chip stays selected throughout.
bool lcdRunInit() {
  spi_bus_config_t busCfg = {};
  busCfg.mosi_io_num = kPinLcdMosi;
  busCfg.miso_io_num = -1;
  busCfg.sclk_io_num = kPinLcdSck;
  busCfg.quadwp_io_num = -1;
  busCfg.quadhd_io_num = -1;
  if (spi_bus_initialize(SPI2_HOST, &busCfg, SPI_DMA_DISABLED) != ESP_OK) return false;
  spi_device_interface_config_t devCfg = {};
  devCfg.command_bits = 1;  // Command or data
  devCfg.address_bits = 8;  // The byte itself
  devCfg.mode = 0;
  devCfg.clock_speed_hz = kLcdSpiClockHz;
  devCfg.spics_io_num = -1;  // Chip select is on the expander
  devCfg.queue_size = 1;
  if (spi_bus_add_device(SPI2_HOST, &devCfg, &lcdSpi) != ESP_OK) {
    spi_bus_free(SPI2_HOST);
    return false;
  }

  bool ok = lcdSendInitOperations();
  // Deselect the panel before the pins are released, so a level change on
  // the clock line cannot reach it as a stray bit.
  ok = expanderSetBit(kExpanderLcdCs, true) && ok;
  spi_bus_remove_device(lcdSpi);
  lcdSpi = nullptr;
  spi_bus_free(SPI2_HOST);
  return ok;
}

// Resets the LCD controller and selects it for the register setup.
bool lcdResetAndSelect() {
  bool ok = expanderSetBit(kExpanderLcdCs, true);
  ok = expanderSetBit(kExpanderLcdReset, false) && ok;
  delay(10);
  ok = expanderSetBit(kExpanderLcdReset, true) && ok;
  delay(120);
  return expanderSetBit(kExpanderLcdCs, false) && ok;
}

// Pulses the touch controller reset line, which hangs off the expander.
// Read-modify-write so the LCD reset and chip select bits stay untouched.
bool resetTouchController() {
  uint8_t config = 0;
  uint8_t output = 0;
  if (!expanderRead(kExpanderRegConfig, &config) ||
      !expanderRead(kExpanderRegOutput, &output)) {
    return false;
  }
  const uint8_t mask = 1u << kExpanderTouchReset;
  bool ok = expanderWrite(kExpanderRegConfig, config & ~mask);  // Output.
  ok = expanderWrite(kExpanderRegOutput, output & ~mask) && ok;  // Low.
  delay(20);
  ok = expanderWrite(kExpanderRegOutput, output | mask) && ok;  // High.
  delay(100);
  return ok;
}

// LVGL read callback: reports the first touch point, if any.
void readTouch(lv_indev_drv_t*, lv_indev_data_t* data) {
  uint8_t raw[5] = {0};
  Wire.beginTransmission(kTouchAddress);
  Wire.write(kTouchRegFingerCount);
  bool ok = Wire.endTransmission() == 0 &&
            Wire.requestFrom(kTouchAddress, static_cast<uint8_t>(5)) == 5;
  if (ok) {
    for (auto& b : raw) b = Wire.read();
  }
  if (!ok || raw[0] == 0) {
    data->state = LV_INDEV_STATE_REL;  // Keeps the last point for release.
    return;
  }
  data->state = LV_INDEV_STATE_PR;
  data->point.x = ((raw[1] & 0x0F) << 8) | raw[2];
  data->point.y = ((raw[3] & 0x0F) << 8) | raw[4];
}

// Called from the LCD interrupt once per frame, at vsync.
bool IRAM_ATTR onVsync(esp_lcd_panel_handle_t, esp_lcd_rgb_panel_event_data_t*, void*) {
  const uint32_t now = static_cast<uint32_t>(esp_timer_get_time());
  if (vsyncSeen) measuredFrameUs = now - lastVsyncUs;
  lastVsyncUs = now;
  vsyncSeen = true;
  return false;
}

// The scan-out timing with the measured frame time, if it is plausible.
ScanoutTiming scanoutTiming() {
  ScanoutTiming t = kScanoutDefault;
  const uint32_t measured = measuredFrameUs;
  if (measured > t.frameUs * 3 / 4 && measured < t.frameUs * 5 / 4) t.frameUs = measured;
  return t;
}

// Waits `us` microseconds: sleeps for the bulk, so other tasks can run, and
// spins for the last stretch, which a 1 ms tick cannot time.
void waitUs(uint32_t us) {
  const uint32_t start = static_cast<uint32_t>(esp_timer_get_time());
  if (us > 2000) vTaskDelay(pdMS_TO_TICKS((us - 1000) / 1000));
  while (static_cast<uint32_t>(esp_timer_get_time()) - start < us) {
  }
}

// Waits until the band ending at `lastRow` can be written without tearing
// (see scanout_logic.h). Does nothing if the vsync interrupt is not running.
void waitForScanout(int lastRow) {
  const ScanoutTiming t = scanoutTiming();
  const uint32_t vsync = lastVsyncUs;  // Before the clock, so it is never later
  const uint32_t now = static_cast<uint32_t>(esp_timer_get_time());
  const uint32_t sinceVsync = now - vsync;
  if (!vsyncSeen || sinceVsync > 2 * t.frameUs) {
    redrawStarted = false;
    return;
  }
  if (!redrawStarted) {
    const uint32_t wait = scanoutFirstWaitUs(t, lastRow, sinceVsync, kScanoutSlackUs);
    waitUs(wait);
    redrawReferenceUs = scanoutReferenceUs(t, lastRow, now + wait);
    redrawStarted = true;
  } else {
    waitUs(scanoutBandWaitUs(t, lastRow, redrawReferenceUs, now));
  }
}

// Copies one band rendered by LVGL into the frame buffer and writes it back
// from the CPU cache to PSRAM, where the panel reads it.
void flushToPanel(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* pixels) {
  const int w = area->x2 - area->x1 + 1;
  const int h = area->y2 - area->y1 + 1;
  waitForScanout(area->y2);
  const uint16_t* src = reinterpret_cast<const uint16_t*>(pixels);
  uint16_t* dst = frameBuffer + area->y1 * kDisplayWidth + area->x1;
  for (int row = 0; row < h; row++) {
    memcpy(dst + row * kDisplayWidth, src + row * w, w * sizeof(uint16_t));
  }
  Cache_WriteBack_Addr(reinterpret_cast<uint32_t>(dst),
                       (kDisplayWidth * (h - 1) + w) * sizeof(uint16_t));
  if (lv_disp_flush_is_last(drv)) redrawStarted = false;
  lv_disp_flush_ready(drv);
}

// Starts the RGB bus. Arduino_GFX sets up the same panel, but on this core
// (ESP-IDF 4.4) it offers no way to hear about vsync, which writing behind
// the panel needs; the settings below are the ones it used.
bool startRgbPanel() {
  esp_lcd_rgb_panel_config_t cfg = {};
  cfg.clk_src = LCD_CLK_SRC_PLL160M;
  cfg.timings.pclk_hz = kPixelClockHz;
  cfg.timings.h_res = kDisplayWidth;
  cfg.timings.v_res = kDisplayHeight;
  cfg.timings.hsync_pulse_width = kHsyncPulse;
  cfg.timings.hsync_back_porch = kHsyncBackPorch;
  cfg.timings.hsync_front_porch = kHsyncFrontPorch;
  cfg.timings.vsync_pulse_width = kVsyncPulse;
  cfg.timings.vsync_back_porch = kVsyncBackPorch;
  cfg.timings.vsync_front_porch = kVsyncFrontPorch;
  // Sync pulses active high, data on the rising clock edge.
  cfg.timings.flags.hsync_idle_low = 0;
  cfg.timings.flags.vsync_idle_low = 0;
  cfg.timings.flags.de_idle_high = 0;
  cfg.timings.flags.pclk_active_neg = 0;
  cfg.timings.flags.pclk_idle_high = 0;
  cfg.data_width = 16;  // RGB565
  cfg.sram_trans_align = 8;
  cfg.psram_trans_align = 64;
  cfg.hsync_gpio_num = 38;
  cfg.vsync_gpio_num = 39;
  cfg.de_gpio_num = 40;
  cfg.pclk_gpio_num = 41;
  // Data lines, least significant first: B0-B4, G0-G5, R0-R4.
  const int dataPins[16] = {5, 45, 48, 47, 21, 14, 13, 12, 11, 10, 9, 46, 3, 8, 18, 17};
  for (int i = 0; i < 16; i++) cfg.data_gpio_nums[i] = dataPins[i];
  cfg.disp_gpio_num = -1;
  cfg.on_frame_trans_done = onVsync;
  cfg.user_ctx = nullptr;
  cfg.flags.disp_active_low = 1;
  cfg.flags.fb_in_psram = 1;  // One frame buffer, in PSRAM

  if (esp_lcd_new_rgb_panel(&cfg, &rgbPanel) != ESP_OK ||
      esp_lcd_panel_reset(rgbPanel) != ESP_OK || esp_lcd_panel_init(rgbPanel) != ESP_OK) {
    return false;
  }
  // ESP-IDF 4.4 has no call to get the frame buffer; Arduino_GFX reads it
  // from the driver's own struct in the same way.
  frameBuffer = reinterpret_cast<uint16_t*>(
      __containerof(rgbPanel, esp_rgb_panel_t, base)->fb);
  if (frameBuffer == nullptr) return false;
  memset(frameBuffer, 0, kDisplayWidth * kDisplayHeight * sizeof(uint16_t));
  Cache_WriteBack_Addr(reinterpret_cast<uint32_t>(frameBuffer),
                       kDisplayWidth * kDisplayHeight * sizeof(uint16_t));
  return true;
}

}  // namespace

bool displayInit() {
  Wire.begin(kPinI2cSda, kPinI2cScl);

  // Arduino_GFX's own buses do not fit this board: Arduino_XCA9554SWSPI
  // drives clock and data through the expander too, and with the bit-banged
  // Arduino_SWSPI the panel missed commands (wrong colors or no picture). The
  // register setup therefore runs here, before the RGB panel starts.
  if (!lcdResetAndSelect()) {
    Serial.println("Display: I/O expander not responding");
    return false;
  }
  const bool initOk = lcdRunInit();
  if (!initOk) {
    Serial.println("Display: panel register setup failed");
    return false;
  }

  if (!startRgbPanel()) {
    Serial.println("Display: panel init failed");
    return false;
  }

  // Backlight PWM. Brightness 0 until the first frame is drawn.
  ledcSetup(kBacklightChannel, kBacklightFrequencyHz, kBacklightResolutionBits);
  ledcAttachPin(kPinBacklight, kBacklightChannel);
  displaySetBacklight(0);

  lv_init();

  const size_t bufBytes = kDrawBufferPixels * sizeof(lv_color_t);
  auto* buf1 = static_cast<lv_color_t*>(
      heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  auto* buf2 = static_cast<lv_color_t*>(
      heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (buf1 == nullptr || buf2 == nullptr) {
    Serial.println("Display: could not allocate LVGL buffers in internal RAM");
    return false;
  }
  lv_disp_draw_buf_init(&drawBuf, buf1, buf2, kDrawBufferPixels);

  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = kDisplayWidth;
  dispDrv.ver_res = kDisplayHeight;
  dispDrv.flush_cb = flushToPanel;
  dispDrv.draw_buf = &drawBuf;
  lv_disp_drv_register(&dispDrv);

  touchStarted = resetTouchController();
  if (!touchStarted) {
    Serial.println("Display: touch reset failed, touch may not work");
  }
  lv_indev_drv_init(&indevDrv);
  indevDrv.type = LV_INDEV_TYPE_POINTER;
  indevDrv.read_cb = readTouch;
  ui::applyTouchFeel(&indevDrv);  // Glide after a flick, see touch_feel.h.
  lv_indev_drv_register(&indevDrv);

  return true;
}

bool displayTouchStarted() { return touchStarted; }

void displaySetBacklight(uint8_t percent) {
  if (percent > 100) {
    percent = 100;
  }
  constexpr uint32_t kMaxDuty = (1u << kBacklightResolutionBits) - 1;
  ledcWrite(kBacklightChannel, kMaxDuty * percent / 100);
}

void displayUpdate() {
  lv_timer_handler();
}
