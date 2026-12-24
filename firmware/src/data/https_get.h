#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include <functional>

#include "data/fetch_budget.h"

// One HTTPS GET that always ends within fetchbudget::kAttemptMs (issue #190),
// for the aircraft, the weather, the postcode lookup and the IP location.
//
// - The connect, the TLS handshake and the wait for the answer headers each
//   get a limited share of the time (fetchbudget::stageTimeouts). The core
//   would otherwise wait up to 120 s for the handshake.
// - The body is read in our own loop that stops at the deadline, also when
//   the server keeps the connection open and sends nothing.
// - The request uses HTTP/1.0, so the server sends the body in one piece
//   (no chunked encoding) and closes the connection at the end.
// - Only one request runs at a time on the whole board (the aircraft task
//   and the background task share a lock), so two TLS sessions never take
//   the internal memory at the same time. The wait for the lock does not
//   count towards the time limit of the request.
//
// Nothing secret is sent and only public data is fetched, so the certificate
// is not pinned (no CA bundle to maintain on the device).
//
// The body goes to PSRAM when the board has it, so a large answer does not
// take the internal heap that Wi-Fi, TLS and LVGL need.
class HttpsGet {
 public:
  // Results of get() besides the HTTP status and HTTPClient's own errors.
  static constexpr int kErrorTimeout = -100;   // The deadline passed
  static constexpr int kErrorTooLarge = -101;  // Answer above maxBodyBytes or out of memory
  static constexpr int kErrorBusy = -102;      // Another request held the lock too long
  static constexpr int kErrorDns = -103;       // The host name could not be looked up

  explicit HttpsGet(size_t maxBodyBytes) : maxBody_(maxBodyBytes) {}
  ~HttpsGet();
  HttpsGet(const HttpsGet&) = delete;
  HttpsGet& operator=(const HttpsGet&) = delete;

  // Answer headers to keep, read with header() after get(). The array must
  // stay valid until get() returns.
  void collectHeaders(const char* names[], size_t count) {
    headerNames_ = names;
    headerCount_ = count;
  }

  // Called with millis() when this request gets its turn and starts, after
  // the wait for the lock. The time limit counts from there.
  void onStart(std::function<void(uint32_t)> callback) { onStart_ = callback; }

  // Sends the request. On HTTP 200 it also reads the whole body. Returns the
  // HTTP status (> 0) or a negative error: HTTPClient's codes or the
  // kError* values above. Call once per object.
  int get(const char* host, const char* path);

  String header(const char* name) { return http_.header(name); }
  const char* body() const { return data_ != nullptr ? data_ : ""; }
  size_t length() const { return length_; }
  // How long the request took, without the wait for the lock.
  uint32_t elapsedMs() const { return elapsedMs_; }

 private:
  int readBody(const fetchbudget::Deadline& deadline);
  bool append(const uint8_t* bytes, size_t count);

  WiFiClientSecure client_;
  HTTPClient http_;
  bool began_ = false;
  const char** headerNames_ = nullptr;
  size_t headerCount_ = 0;
  size_t maxBody_;
  char* data_ = nullptr;
  size_t length_ = 0;
  size_t capacity_ = 0;
  uint32_t elapsedMs_ = 0;
  std::function<void(uint32_t)> onStart_;
};
