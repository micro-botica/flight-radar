#include "https_get.h"

#include <WiFi.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace {

// A request that holds the lock ends within kAttemptMs, or right after a
// slow DNS lookup (up to 15 s), so this is always enough to get a turn.
constexpr uint32_t kLockWaitMs = fetchbudget::kAttemptMs + 17000;
constexpr uint32_t kPollMs = 5;  // Pause while the server has sent nothing new

// Only one HTTPS request at a time on the whole board.
SemaphoreHandle_t requestLock() {
  static SemaphoreHandle_t lock = xSemaphoreCreateMutex();
  return lock;
}

class LockGuard {
 public:
  LockGuard() : held_(xSemaphoreTake(requestLock(), pdMS_TO_TICKS(kLockWaitMs)) == pdTRUE) {}
  ~LockGuard() {
    if (held_) xSemaphoreGive(requestLock());
  }
  bool held() const { return held_; }

 private:
  bool held_;
};

}  // namespace

HttpsGet::~HttpsGet() {
  if (began_) http_.end();
  heap_caps_free(data_);
}

int HttpsGet::get(const char* host, const char* path) {
  LockGuard lock;
  if (!lock.held()) return kErrorBusy;
  const uint32_t start = millis();
  if (onStart_) onStart_(start);
  const fetchbudget::Deadline deadline(start);
  const int code = [&]() -> int {
    // Look the name up first: this can take up to 15 s on a bad network and
    // the stages below get what is left. The client finds the address in
    // the DNS cache afterwards.
    IPAddress address;
    if (!WiFi.hostByName(host, address)) return kErrorDns;
    fetchbudget::Timeouts t;
    if (!fetchbudget::stageTimeouts(deadline.remainingMs(millis()), t)) return kErrorTimeout;
    client_.setInsecure();
    client_.setHandshakeTimeout(t.handshakeS);
    http_.setConnectTimeout(static_cast<int32_t>(t.connectMs));
    http_.setTimeout(static_cast<uint16_t>(t.readMs));
    http_.useHTTP10(true);
    http_.setReuse(false);
    http_.setUserAgent("flight-radar/0.2 (ESP32)");
    if (headerNames_ != nullptr) http_.collectHeaders(headerNames_, headerCount_);
    const String url = String("https://") + host + path;
    if (!http_.begin(client_, url)) return HTTPC_ERROR_CONNECTION_REFUSED;
    began_ = true;
    const int status = http_.GET();
    if (status != HTTP_CODE_OK) return status;
    return readBody(deadline);
  }();
  // Close the connection while the lock is still held, so the memory of
  // this TLS session is free before the next request starts. The collected
  // headers stay readable.
  if (began_) http_.end();
  began_ = false;
  client_.stop();
  elapsedMs_ = millis() - start;
  return code;
}

int HttpsGet::readBody(const fetchbudget::Deadline& deadline) {
  using fetchbudget::BodyStep;
  const long expected = http_.getSize();  // -1 without Content-Length
  uint8_t buffer[1024];
  for (;;) {
    const int available = client_.available();
    const BodyStep step =
        fetchbudget::bodyStep(deadline.expired(millis()), available > 0 ? available : 0,
                              client_.connected(), expected, length_);
    switch (step) {
      case BodyStep::Read: {
        size_t want = static_cast<size_t>(available);
        if (want > sizeof(buffer)) want = sizeof(buffer);
        const int got = client_.read(buffer, want);
        if (got > 0 && !append(buffer, static_cast<size_t>(got))) return kErrorTooLarge;
        break;
      }
      case BodyStep::Wait:
        delay(kPollMs);
        break;
      case BodyStep::Done:
        return HTTP_CODE_OK;
      case BodyStep::TimedOut:
        return kErrorTimeout;
      case BodyStep::Cut:
        return HTTPC_ERROR_CONNECTION_LOST;
    }
  }
}

bool HttpsGet::append(const uint8_t* bytes, size_t count) {
  const size_t needed = length_ + count + 1;  // Room for the closing '\0'
  if (needed > capacity_) {
    if (needed > maxBody_ + 1) return false;
    size_t capacity = capacity_ == 0 ? 4 * 1024 : capacity_;
    while (capacity < needed) capacity *= 2;
    if (capacity > maxBody_ + 1) capacity = maxBody_ + 1;
    const uint32_t caps = psramFound() ? MALLOC_CAP_SPIRAM : MALLOC_CAP_DEFAULT;
    char* bigger = static_cast<char*>(heap_caps_realloc(data_, capacity, caps));
    if (bigger == nullptr) return false;  // data_ is still valid and freed later
    data_ = bigger;
    capacity_ = capacity;
  }
  memcpy(data_ + length_, bytes, count);
  length_ += count;
  data_[length_] = '\0';
  return true;
}
