#include "update_guard.h"

#include <Arduino.h>
#include <esp_ota_ops.h>

#include <atomic>

#include "data/ota_core.h"

// The Arduino core approves every new version before setup() runs, unless this
// (weak) function says that the app does it later.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

std::atomic<bool> onTrial{false};
ota::HealthCheck health;

void approve() {
  const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
  if (err != ESP_OK) Serial.printf("Update: could not approve this version, error %d\n", (int)err);
}

// A task of its own, so it also works when setup() or loop() hangs.
void deadlineTask(void*) {
  while (onTrial && millis() < ota::HealthCheck::kDeadlineMs) vTaskDelay(pdMS_TO_TICKS(500));
  // Only one of this task and update() decides.
  if (onTrial.exchange(false)) {
    Serial.println("Update: this version does not work, going back to the previous one");
    Serial.flush();
    esp_ota_mark_app_invalid_rollback_and_reboot();
    // Only returns when there is no other version. Then this one has to do.
    Serial.println("Update: no previous version to go back to");
    approve();
  }
  vTaskDelete(nullptr);
}

}  // namespace

namespace updateguard {

void begin() {
  esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (esp_ota_get_state_partition(running, &state) != ESP_OK) state = ESP_OTA_IMG_UNDEFINED;
  Serial.printf("Update: running from %s%s\n", running->label,
                state == ESP_OTA_IMG_PENDING_VERIFY ? ", new version on trial" : "");
  if (rolledBack()) Serial.println("Update: the last update was undone");
  if (state != ESP_OTA_IMG_PENDING_VERIFY) return;
  onTrial = true;
  if (xTaskCreatePinnedToCore(deadlineTask, "update", 8192, nullptr, 2, nullptr, 0) != pdPASS) {
    Serial.println("Update: no memory for the deadline");
  }
}

void update(bool displayStarted, bool touchStarted) {
  if (!onTrial || !health.healthy(displayStarted, touchStarted, millis())) return;
  if (!onTrial.exchange(false)) return;
  approve();
  Serial.println("Update: this version works, approved");
}

bool pending() { return onTrial; }

bool rolledBack() { return esp_ota_get_last_invalid_partition() != nullptr; }

}  // namespace updateguard
