// Swiping between screens and the page dots.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/ui/navigation_logic.h"
#include "test_check.h"

// Screen navigation rules (no LVGL needed).
static void testNavigation() {
  CHECK(navTarget(Screen::Radar, Swipe::Left) == Screen::Clock);
  CHECK(navTarget(Screen::Clock, Swipe::Left) == Screen::Weather);
  CHECK(navTarget(Screen::Weather, Swipe::Left) == Screen::Weather);
  CHECK(navTarget(Screen::Weather, Swipe::Right) == Screen::Clock);
  CHECK(navTarget(Screen::Clock, Swipe::Right) == Screen::Radar);
  CHECK(navTarget(Screen::Radar, Swipe::Right) == Screen::Radar);
  CHECK(navTarget(Screen::Radar, Swipe::Up) == Screen::List);
  CHECK(navTarget(Screen::Radar, Swipe::Down) == Screen::Settings);
  CHECK(navTarget(Screen::Clock, Swipe::Up) == Screen::Clock);
  CHECK(navTarget(Screen::Weather, Swipe::Down) == Screen::Settings);
  CHECK(navTarget(Screen::Weather, Swipe::Up) == Screen::Weather);
  CHECK(navTarget(Screen::List, Swipe::Down) == Screen::Radar);
  CHECK(navTarget(Screen::List, Swipe::Left) == Screen::List);
  CHECK(navTarget(Screen::Settings, Swipe::Up) == Screen::Radar);
  CHECK(navTarget(Screen::Radar, Swipe::None) == Screen::Radar);
  CHECK(navPageIndex(Screen::Weather) == 2);
  CHECK(navPageIndex(Screen::List) == -1);
  CHECK(navPageScreen(1, Screen::Radar) == Screen::Clock);
  CHECK(navPageScreen(7, Screen::List) == Screen::List);
}

void runNavigationTests() {
  testNavigation();
}
