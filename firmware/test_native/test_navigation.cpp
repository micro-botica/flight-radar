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

// Dragging the pages with the finger and settling on release (#191, #188).
static void testDrag() {
  // Small movements are still a tap; after that the larger axis wins.
  CHECK(navDragAxis(5, -4) == DragAxis::Undecided);
  CHECK(navDragAxis(-12, 3) == DragAxis::Horizontal);
  CHECK(navDragAxis(4, 15) == DragAxis::Vertical);
  CHECK(navDragAxis(10, 10) == DragAxis::Vertical);  // Diagonal: up/down swipes keep working

  // The strip follows the finger, slower past the first and last page.
  CHECK(navPagePos(2) == 960);
  CHECK(navDragPos(0, -100) == 100);
  CHECK(navDragPos(480, 100) == 380);
  CHECK(navDragPos(0, 90) == -30);
  CHECK(navDragPos(960, -90) == 990);

  CHECK(navVelocity(-40, 80) == -500);
  CHECK(navVelocity(10, 0) == 0);

  // Slow release: on after a third of the display, otherwise back.
  CHECK(navReleasePage(0, 159, 0) == 0);
  CHECK(navReleasePage(0, 160, 0) == 1);
  CHECK(navReleasePage(1, 480 - 200, 0) == 0);
  CHECK(navReleasePage(1, 480 + 100, -100) == 1);
  // Never past the first or last page, never more than one page.
  CHECK(navReleasePage(0, -150, 0) == 0);
  CHECK(navReleasePage(2, 960 + 150, 0) == 2);
  CHECK(navReleasePage(0, 470, 0) == 1);
  // A fast flick goes on even when short, but not when hardly moved.
  CHECK(navReleasePage(0, 60, -600) == 1);
  CHECK(navReleasePage(2, 960 - 60, 600) == 1);
  CHECK(navReleasePage(0, 10, -600) == 0);
  // Dragged far but flicked back: stays.
  CHECK(navReleasePage(0, 300, 600) == 0);
  CHECK(navReleasePage(2, 960 + 60, -600) == 2);

  // About 200 ms for a page, shorter to spring back, capped for two pages.
  CHECK(navSettleMs(480) == 200);
  CHECK(navSettleMs(-48) == 110);
  CHECK(navSettleMs(960) == 250);

  // The pill slides from dot to dot with the strip (dots 48 px apart).
  CHECK(navPillCenter(0, 48) == 24);
  CHECK(navPillCenter(240, 48) == 48);
  CHECK(navPillCenter(960, 48) == 120);
  CHECK(navPillCenter(-50, 48) == 24);
  CHECK(navPillCenter(1100, 48) == 120);
}

void runNavigationTests() {
  testNavigation();
  testDrag();
}
