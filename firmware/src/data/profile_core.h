#pragma once

// Pure decision logic for ProfileStore, without Arduino or NVS so it can be
// tested on a PC.

namespace profilecore {

// What to do when the active profile is set to newIndex.
struct ActiveChange {
  bool save = false;    // write to flash: the stored index differs
  bool notify = false;  // tell the listeners: the active profile differs
};

// storedActive is the index that is in flash now, currentActive the one in
// use. They can differ after loading, for example when the stored index was
// out of range. Writing flash pauses PSRAM and cache access (it can disturb
// the display), so only save when the stored index really changes.
inline ActiveChange activeChange(int storedActive, int currentActive, int newIndex) {
  ActiveChange c;
  c.save = newIndex != storedActive;
  c.notify = newIndex != currentActive;
  return c;
}

}  // namespace profilecore
