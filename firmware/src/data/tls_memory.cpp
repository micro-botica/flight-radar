#include "tls_memory.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>
#include <string.h>

#include <atomic>

namespace {

constexpr uint32_t kInternal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
// The record buffers are 16 kB plus a header and padding. Smaller blocks (the
// handshake) use the normal memory.
constexpr size_t kBlockBytes = 17 * 1024;
constexpr size_t kLargeBytes = 16 * 1024;
constexpr int kBlockCount = 2;  // One to receive and one to send

alignas(16) uint8_t blocks[kBlockCount][kBlockBytes];
std::atomic_flag inUse[kBlockCount] = {ATOMIC_FLAG_INIT, ATOMIC_FLAG_INIT};

void* tlsCalloc(size_t count, size_t size) {
  size_t bytes = 0;
  if (__builtin_mul_overflow(count, size, &bytes)) return nullptr;
  if (bytes >= kLargeBytes && bytes <= kBlockBytes) {
    for (int i = 0; i < kBlockCount; i++) {
      if (inUse[i].test_and_set(std::memory_order_acquire)) continue;
      memset(blocks[i], 0, bytes);
      return blocks[i];
    }
  }
  return heap_caps_calloc(count, size, kInternal);
}

void tlsFree(void* block) {
  for (int i = 0; i < kBlockCount; i++) {
    if (block != blocks[i]) continue;
    inUse[i].clear(std::memory_order_release);
    return;
  }
  heap_caps_free(block);
}

}  // namespace

void tlsReserveMemory() {
  // Blocks that were allocated before this call are freed correctly too.
  if (mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree) != 0) {
    Serial.println("TLS: could not reserve memory");
  }
}
