#pragma once

// Memory for lists that are only read or written now and then, such as a copy
// of the aircraft every 10 s (issue #231). On the board they go to PSRAM, so
// the scarce internal memory stays free for Wi-Fi, TLS and LVGL. On a PC and
// in the browser preview this is normal memory.
//
// Do not use it for data that is needed for every frame or that moves in
// large bursts: the picture is read from PSRAM all the time and shifts
// sideways when something else takes too much of its bandwidth (#173, #227).

#include <stddef.h>
#include <stdlib.h>

#if defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#endif

#include <new>

// Room for `count` items, each with its default values. Falls back to
// internal memory without PSRAM. Returns nullptr when there is no memory at
// all. The lists live as long as the program, so there is no function to free
// them.
template <typename T>
T* allocateList(size_t count) {
#if defined(ESP_PLATFORM)
  void* memory = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (memory == nullptr) memory = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_8BIT);
#else
  void* memory = malloc(count * sizeof(T));
#endif
  if (memory == nullptr) return nullptr;
  T* items = static_cast<T*>(memory);
  for (size_t i = 0; i < count; i++) new (&items[i]) T();
  return items;
}
