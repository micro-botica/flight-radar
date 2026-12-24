// Location profiles: when switching the active profile writes to flash.
#include "../src/data/profile_core.h"
#include "test_check.h"

static void testActiveChange() {
  // Reconnecting to the network of the profile that is already active: no
  // flash write and no listeners.
  profilecore::ActiveChange c = profilecore::activeChange(1, 1, 1);
  CHECK(!c.save);
  CHECK(!c.notify);

  // Another profile: save and notify.
  c = profilecore::activeChange(1, 1, 2);
  CHECK(c.save);
  CHECK(c.notify);

  // First profile added (nothing active yet): save and notify.
  c = profilecore::activeChange(-1, -1, 0);
  CHECK(c.save);
  CHECK(c.notify);

  // Stored index was out of range and fell back to 0 on load: selecting 0
  // fixes the stored value without telling the listeners again.
  c = profilecore::activeChange(5, 0, 0);
  CHECK(c.save);
  CHECK(!c.notify);
}

static void testStoredName() {
  using profilecore::storedName;
  puts("a profile name that is taken gets a number");
  CHECK(storedName("Thuis", {}) == "Thuis");
  CHECK(storedName("  Thuis ", {}) == "Thuis");
  CHECK(storedName("Werk", {"Thuis"}) == "Werk");
  CHECK(storedName("Thuis", {"Thuis"}) == "Thuis 2");
  CHECK(storedName("Thuis", {"Thuis", "Thuis 2"}) == "Thuis 3");
  CHECK(storedName("Thuis", {"Thuis", "Thuis 3"}) == "Thuis 2");
  // Spaces around the name and capitals do not make another name.
  CHECK(storedName(" tHUIS ", {"Thuis"}) == "tHUIS 2");
  CHECK(storedName("Thuis", {" Thuis ", "THUIS 2"}) == "Thuis 3");
  CHECK(storedName("CAF\xC3\x89", {"caf\xC3\xA9"}) == "CAF\xC3\x89 2");
  // Typing a number that is taken counts on.
  CHECK(storedName("Thuis 2", {"Thuis", "Thuis 2"}) == "Thuis 3");
  CHECK(storedName("Thuis 9", {"Thuis 9"}) == "Thuis 10");
  CHECK(storedName("Kantoor 2026", {"Kantoor 2026"}) == "Kantoor 2026 2");
  CHECK(storedName("2", {"2"}) == "2 2");
  CHECK(storedName("   ", {"Thuis"}) == "");
}

static void testStoredNameUpdate() {
  using profilecore::storedName;
  puts("saving a profile without renaming it keeps the name");
  CHECK(storedName("Thuis", {"Thuis", "Werk"}, 0) == "Thuis");
  CHECK(storedName("Thuis 2", {"Thuis", "Thuis 2"}, 1) == "Thuis 2");
  // Duplicates from an older firmware stay until one is renamed.
  CHECK(storedName("Thuis", {"Thuis", "Thuis"}, 0) == "Thuis");
  CHECK(storedName("Thuis", {"Thuis", "Thuis"}, 1) == "Thuis");
  // Renaming: only the names of the other profiles count.
  CHECK(storedName("THUIS", {"Thuis", "Werk"}, 0) == "THUIS");
  CHECK(storedName("Thuis", {"Thuis", "Werk"}, 1) == "Thuis 2");
}

static void testStoredNameLength() {
  using profilecore::storedName;
  puts("a numbered name stays within 24 bytes and never cuts a character");
  const std::string full = "abcdefghijklmnopqrstuvwx";
  CHECK(full.size() == profilecore::kNameMaxBytes);
  CHECK(storedName(full, {}) == full);
  CHECK(storedName(full, {full}, 0) == full);
  CHECK(storedName(full, {full}) == "abcdefghijklmnopqrstuv 2");
  CHECK(storedName(full, {full, "abcdefghijklmnopqrstuv 2"}) == "abcdefghijklmnopqrstuv 3");
  // A two-digit number takes one more character.
  const std::string nine = "abcdefghijklmnopqrstuv 9";
  CHECK(storedName(nine, {nine}) == "abcdefghijklmnopqrstu 10");
  // An accented letter on the cut goes as a whole.
  const std::string accent = "abcdefghijklmnopqrstu\xC3\xA9x";
  CHECK(accent.size() == 24);
  CHECK(storedName(accent, {accent}) == "abcdefghijklmnopqrstu 2");
  // Just before the cut it stays.
  const std::string before = "abcdefghijklmnopqrst\xC3\xA9xy";
  CHECK(storedName(before, {before}) == "abcdefghijklmnopqrst\xC3\xA9 2");
  // An emoji of four bytes on the cut.
  const std::string emoji = "abcdefghijklmnopqrst\xF0\x9F\x8F\xA0";
  CHECK(emoji.size() == 24);
  CHECK(storedName(emoji, {emoji}) == "abcdefghijklmnopqrst 2");
  // No double space when the cut falls after a space.
  const std::string space = "abcdefghijklmnopqrstu vw";
  CHECK(storedName(space, {space}) == "abcdefghijklmnopqrstu 2");
}

void runProfileTests() {
  testActiveChange();
  testStoredName();
  testStoredNameUpdate();
  testStoredNameLength();
}
