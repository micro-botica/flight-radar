#pragma once

// Pure screen navigation rules, free of LVGL so they can be tested on a PC.
//
// Layout: radar, clock and weather sit in a row (swipe left and right). The
// list is reached by swiping up on the radar. Settings open by swiping down
// on any of the three main screens and close back to the screen they came
// from (navAfterSettings()).

enum class Screen { Radar, Clock, Weather, List, Settings };

enum class Swipe { None, Left, Right, Up, Down };

constexpr int kPageCount = 3;  // Radar, clock, weather: the screens with dots

// Where a swipe leads from `current`. Returns `current` if the swipe does
// nothing there. A swipe is the direction the finger moves.
constexpr Screen navTarget(Screen current, Swipe swipe) {
  switch (current) {
    case Screen::Radar:
      return swipe == Swipe::Left   ? Screen::Clock
             : swipe == Swipe::Up   ? Screen::List
             : swipe == Swipe::Down ? Screen::Settings
                                    : current;
    case Screen::Clock:
      return swipe == Swipe::Left    ? Screen::Weather
             : swipe == Swipe::Right ? Screen::Radar
             : swipe == Swipe::Down  ? Screen::Settings
                                     : current;
    case Screen::Weather:
      return swipe == Swipe::Right  ? Screen::Clock
             : swipe == Swipe::Down ? Screen::Settings
                                    : current;
    case Screen::List:
      return swipe == Swipe::Down ? Screen::Radar : current;
    case Screen::Settings:
      return swipe == Swipe::Up ? Screen::Radar : current;
  }
  return current;
}

// Page dot index (0 to 2) of a screen, or -1 for screens without dots.
constexpr int navPageIndex(Screen screen) {
  return screen == Screen::Radar     ? 0
         : screen == Screen::Clock   ? 1
         : screen == Screen::Weather ? 2
                                     : -1;
}

// Screen behind page dot `index`, or `fallback` when the index is invalid.
constexpr Screen navPageScreen(int index, Screen fallback) {
  return index == 0   ? Screen::Radar
         : index == 1 ? Screen::Clock
         : index == 2 ? Screen::Weather
                      : fallback;
}

// Swiping between the pages follows the finger (#191).
//
// The pages lie in a strip, each one display wide. The strip position is the
// x of its left edge as seen through the display, counted in pixels from the
// radar: 0 shows the radar, kPageWidth the clock, 2 * kPageWidth the weather.
// While the finger is down the strip moves with it; on release it settles on
// a page with a short animation.

constexpr int kPageWidth = 480;          // One page is one display width
constexpr int kDragStartPx = 10;         // Movement before a drag counts
constexpr int kDragCommitPx = kPageWidth / 3;  // Drag further than this: next page
constexpr int kFlickPxPerS = 400;        // Release faster than this: next page
constexpr int kFlickMinPx = 20;          // A flick still needs this much drag
constexpr int kEdgeResistance = 3;       // Past the first or last page: 1/3 speed
constexpr int kVelocityWindowMs = 80;    // Release speed is measured over this

enum class DragAxis { Undecided, Horizontal, Vertical };

// Decides what a press that moved (dx, dy) pixels is. Undecided until it has
// moved kDragStartPx. Horizontal follows the finger; Vertical is left to the
// up and down swipes (list and settings).
constexpr DragAxis navDragAxis(int dx, int dy) {
  const int ax = dx < 0 ? -dx : dx;
  const int ay = dy < 0 ? -dy : dy;
  return (ax < kDragStartPx && ay < kDragStartPx) ? DragAxis::Undecided
         : ax > ay                                  ? DragAxis::Horizontal
                                                    : DragAxis::Vertical;
}

// Strip position of page `page`.
constexpr int navPagePos(int page) { return page * kPageWidth; }

// Strip position while dragging: the strip started at `startPos` and the
// finger moved `dx` pixels (negative is left, towards the next page). Past
// the first and last page the strip moves slower, so you feel the edge.
constexpr int navDragPos(int startPos, int dx) {
  const int pos = startPos - dx;
  const int last = navPagePos(kPageCount - 1);
  return pos < 0      ? pos / kEdgeResistance
         : pos > last ? last + (pos - last) / kEdgeResistance
                      : pos;
}

// Finger speed in pixels per second from a movement of `dx` pixels in `dtMs`
// milliseconds. 0 when no time passed.
constexpr int navVelocity(int dx, int dtMs) {
  return dtMs <= 0 ? 0 : static_cast<int>(static_cast<long>(dx) * 1000 / dtMs);
}

// The page to settle on when the finger lets go. `page` is the page the drag
// belongs to, `pos` the strip position at release and `velocity` the finger
// speed in pixels per second (negative is to the left). A fast flick goes on
// (or back, when flicked the other way); otherwise the page goes on when it
// was dragged further than a third of the display. At most one page per drag.
constexpr int navReleasePage(int page, int pos, int velocity) {
  const int moved = pos - navPagePos(page);  // > 0: towards the next page
  const int next = page + 1 < kPageCount ? page + 1 : page;
  const int prev = page > 0 ? page - 1 : page;
  return (velocity <= -kFlickPxPerS && moved >= kFlickMinPx)  ? next
         : (velocity >= kFlickPxPerS && moved <= -kFlickMinPx) ? prev
         : (velocity <= -kFlickPxPerS || velocity >= kFlickPxPerS) ? page
         : moved >= kDragCommitPx                               ? next
         : moved <= -kDragCommitPx                              ? prev
                                                                : page;
}

// Duration of the settle animation for `distance` pixels: about 200 ms for a
// whole page, shorter for a small spring back, at most 250 ms.
constexpr int navSettleMs(int distance) {
  const int d = distance < 0 ? -distance : distance;
  const int ms = 100 + d * 100 / kPageWidth;
  return ms > 250 ? 250 : ms;
}

// Center x of the white page pill inside the dots row, for strip position
// `pos`. The dots are `spacing` pixels apart, the first one centered at
// spacing / 2. Between two pages the pill sits between their dots, so it
// slides along with the strip. Clamped to the first and last dot.
constexpr int navPillCenter(int pos, int spacing) {
  const int last = navPagePos(kPageCount - 1);
  const int p = pos < 0 ? 0 : pos > last ? last : pos;
  return spacing / 2 + p * spacing / kPageWidth;
}

// Where the settings screen goes back to ("Gereed" or a swipe up): the main
// screen it was opened from, or the radar when that is unknown.
constexpr Screen navAfterSettings(Screen openedFrom) {
  return navPageIndex(openedFrom) >= 0 ? openedFrom : Screen::Radar;
}
