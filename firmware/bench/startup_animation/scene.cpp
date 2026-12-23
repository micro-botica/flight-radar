#include "scene.h"

#include <math.h>
#include <string.h>

#include "sprites.h"

// sprites.bin as read-only data, seen from the firmware folder. This file is
// not compiled again by itself when only sprites.bin changes.
asm(".section .rodata.sprites,\"a\"\n"
    ".balign 4\n"
    ".global bench_sprites\n"
    "bench_sprites:\n"
    ".incbin \"bench/startup_animation/sprites.bin\"\n"
    ".balign 4\n"
    ".previous\n");
extern "C" const uint8_t bench_sprites[];

LV_FONT_DECLARE(font_space_grotesk_600_26);
LV_FONT_DECLARE(font_inter_600_18);

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTick = 1.0f / 12;  // The design works in steps of 1/12 s
constexpr float kCenter = 240;
constexpr float kOuterR = 179;

struct Rect {
  int x1, y1, x2, y2;  // x2 and y2 included
  bool empty() const { return x1 > x2 || y1 > y2; }
};

struct Colors {
  uint32_t bg, accent, dim, name, greeting;
};
constexpr Colors kDay = {0x0A0E13, 0x4CC9F0, 0x2E3B4A, 0xFFFFFF, 0xC9D3DE};
constexpr Colors kNight = {0x000000, 0x1D3A4A, 0x171E26, 0x8E97A3, 0x6E7785};

Method method;
bool night;
Colors colors;
lv_color_t* canvas = nullptr;
uint8_t* spriteRam = nullptr;
float lastT = -1;
int lastTick = -1;

lv_obj_t* background = nullptr;
lv_obj_t* airplane = nullptr;
lv_obj_t* nameLabel = nullptr;
lv_obj_t* greetingLabel = nullptr;
lv_img_dsc_t backgroundDsc;
lv_img_dsc_t airplaneDsc;
lv_img_dsc_t liveDsc[kLiveSpriteCount];

float rad(float deg) { return deg * kPi / 180; }
float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
int minI(int a, int b) { return a < b ? a : b; }
int maxI(int a, int b) { return a > b ? a : b; }
lv_color_t hex(uint32_t c) { return lv_color_hex(c); }
// From color a to color b, p = 0..1.
lv_color_t mix(uint32_t a, uint32_t b, float p) {
  uint32_t out = 0;
  for (int shift = 16; shift >= 0; shift -= 8) {
    const float x = (a >> shift) & 255, y = (b >> shift) & 255;
    out |= static_cast<uint32_t>(x + (y - x) * p + 0.5f) << shift;
  }
  return hex(out);
}

// ---------------------------------------------------------------- route ----

// A straight line (r = 0) or an arc to the right, with its starting point.
struct Part {
  float x, y, heading, r, length;
};
const Part kRoute[] = {
    {470, 419, 270, 0, 230},
    {240, 419, 270, kOuterR, 2 * kPi * kOuterR},
    {240, 419, 270, 117.5f, kPi * 117.5f},
    {240, 184, 90, 96, kPi * 48},
    {336, 280, 180, 48, kPi * 48},
    {240, 280, 0, 0, 40},
};
constexpr float kV0 = 420, kV1 = 760, kV2 = 160;
constexpr float kEnter = 230;
constexpr float kRound = 2 * kPi * kOuterR;
constexpr float kApproach = kPi * (117.5f + 48 + 48) + 40;
constexpr float kTotal = kEnter + kRound + kApproach;
constexpr float kTimeEnter = 2 * kEnter / (kV0 + kV1);
constexpr float kTimeRound = kTimeEnter + kRound / kV1;
constexpr float kTimeLand = kTimeRound + 2 * kApproach / (kV1 + kV2);

float distanceAt(float t) {
  if (t <= 0) return 0;
  if (t < kTimeEnter) return kV0 * t + (kV1 - kV0) * t * t / (2 * kTimeEnter);
  if (t < kTimeRound) return kEnter + kV1 * (t - kTimeEnter);
  const float u = (t < kTimeLand ? t : kTimeLand) - kTimeRound;
  return kEnter + kRound + kV1 * u - (kV1 - kV2) * u * u / (2 * (kTimeLand - kTimeRound));
}

struct Pose {
  float x, y, heading;
};
Pose poseAt(float s) {
  const Part* p = kRoute;
  const Part* last = kRoute + sizeof(kRoute) / sizeof(kRoute[0]) - 1;
  while (p < last && s >= p->length) s -= (p++)->length;
  if (p->r == 0) {
    return {p->x + s * sinf(rad(p->heading)), p->y - s * cosf(rad(p->heading)), p->heading};
  }
  const float h = p->heading + s / p->r * 180 / kPi;
  const float k = rad(p->heading + 90), m = rad(h - 90);
  const float cx = p->x + p->r * sinf(k), cy = p->y - p->r * cosf(k);
  return {cx + p->r * sinf(m), cy - p->r * cosf(m), h};
}

int sizeAt(float s) {
  const float left = kTotal - s;
  return left > 560 ? 96 : left > 400 ? 80 : left > 240 ? 64 : 48;
}

// Angle on the outer ring (0 = north, clockwise) for a distance on the route.
float outerAngle(float s) { return 180 + (s - kEnter) / kRound * 360; }

// ----------------------------------------------------------- inner rings ----

struct Bloom {
  float r;
  int width;
  float angle;  // Where the airplane crosses it
  float start;  // When
  float open;      // Degrees open to each side, as drawn now
  int glow;        // Cooling step of the two ends, 0..3
};
constexpr float kBloomTime = 0.42f;
constexpr float kGlowDeg = 26;
// From the design: "Tijdlijn Thuiskomen". The third ring opens after 2.7 s.
Bloom blooms[2];

float openAt(const Bloom& b, float t) {
  if (t < b.start) return 0;
  const float p = clamp01((t - b.start + kTick) / kBloomTime);
  return 180 * (1 - (1 - p) * (1 - p));
}
int glowAt(const Bloom& b, float t) {
  if (t < b.start) return 0;
  return static_cast<int>(clamp01((t - b.start - kBloomTime + kTick) / (3 * kTick)) * 3 + 0.5f);
}

// --------------------------------------------------------------- drawing ----

void put(int x, int y, lv_color_t c, float cover) {
  if (cover <= 0.02f) return;
  lv_color_t& px = canvas[y * 480 + x];
  px = cover >= 0.98f ? c : lv_color_mix(c, px, static_cast<uint8_t>(cover * 255));
}

// Part of a circle around the center, from angle a to b (0 = north,
// clockwise, b > a), only inside `clip`.
void drawArc(const Rect& clip, float r, float width, float a, float b, lv_color_t c) {
  const float span = b - a;
  if (span <= 0) return;
  const bool full = span >= 359.5f;
  const float ax = sinf(rad(a)), ay = -cosf(rad(a));
  const float bx = sinf(rad(b)), by = -cosf(rad(b));
  const float half = width / 2 + 0.5f;
  const float outer = r + half, inner = r - half;
  for (int y = clip.y1; y <= clip.y2; y++) {
    const float dy = y + 0.5f - kCenter;
    if (dy > outer || dy < -outer) continue;
    const float reach = sqrtf(outer * outer - dy * dy);
    const float gap = inner * inner > dy * dy ? sqrtf(inner * inner - dy * dy) : 0;
    for (int side = -1; side <= 1; side += 2) {
      const float from = side < 0 ? -reach : gap, to = side < 0 ? -gap : reach;
      const int x1 = maxI(clip.x1, static_cast<int>(floorf(kCenter + from)));
      const int x2 = minI(clip.x2, static_cast<int>(ceilf(kCenter + to)) - (side < 0 ? 1 : 0));
      for (int x = x1; x <= x2; x++) {
        const float dx = x + 0.5f - kCenter;
        if (!full) {
          const bool afterA = ax * dy - ay * dx >= 0, beforeB = dx * by - dy * bx >= 0;
          if (span <= 180 ? !(afterA && beforeB) : !(afterA || beforeB)) continue;
        }
        const float d = fabsf(sqrtf(dx * dx + dy * dy) - r);
        put(x, y, c, half - d);
      }
    }
  }
}

void drawLine(const Rect& clip, float x1, float y1, float x2, float y2, float width, lv_color_t c) {
  const float half = width / 2 + 0.5f;
  const float vx = x2 - x1, vy = y2 - y1;
  const float len2 = vx * vx + vy * vy;
  if (len2 < 0.01f) return;
  const float inv = 1 / sqrtf(len2);
  const int top = maxI(clip.y1, static_cast<int>(floorf(fminf(y1, y2) - half)));
  const int bottom = minI(clip.y2, static_cast<int>(ceilf(fmaxf(y1, y2) + half)));
  for (int y = top; y <= bottom; y++) {
    // Where the line runs in this row, so only those pixels are looked at.
    float left = fminf(x1, x2), right = fmaxf(x1, x2);
    if (fabsf(vy) > 0.5f) {
      const float reach = half * sqrtf(len2) / fabsf(vy) + 1;
      const float mid = x1 + (y + 0.5f - y1) * vx / vy;
      left = fmaxf(left, mid - reach);
      right = fminf(right, mid + reach);
    }
    const int xa = maxI(clip.x1, static_cast<int>(floorf(left - half)));
    const int xb = minI(clip.x2, static_cast<int>(ceilf(right + half)));
    for (int x = xa; x <= xb; x++) {
      const float px = x + 0.5f - x1, py = y + 0.5f - y1;
      const float along = (px * vx + py * vy) / len2;
      if (along < 0 || along > 1) continue;
      put(x, y, c, half - fabsf(px * vy - py * vx) * inv);
    }
  }
}

Rect arcRect(float r, float a, float b) {
  float x1 = 480, y1 = 480, x2 = 0, y2 = 0;
  for (int i = 0; i <= 4; i++) {
    const float th = rad(a + (b - a) * i / 4);
    const float x = kCenter + r * sinf(th), y = kCenter - r * cosf(th);
    x1 = fminf(x1, x), x2 = fmaxf(x2, x), y1 = fminf(y1, y), y2 = fmaxf(y2, y);
  }
  return {maxI(0, static_cast<int>(x1) - 3), maxI(0, static_cast<int>(y1) - 3),
          minI(479, static_cast<int>(x2) + 3), minI(479, static_cast<int>(y2) + 3)};
}

// ----------------------------------------------------------------- trail ----

// The trail is a row of fixed pieces of 1/12 s each. Every tick they get one
// shade darker; after six ticks a piece on the outer ring has become the ring.
constexpr int kTrailPieces = 6;
constexpr int kPiecePoints = 14;

float pieceStart(int tick) { return distanceAt(tick * kTick); }

Rect pieceRect(float a, float b) {
  float x1 = 480, y1 = 480, x2 = 0, y2 = 0;
  for (int i = 0; i <= 4; i++) {
    const Pose p = poseAt(a + (b - a) * i / 4);
    x1 = fminf(x1, p.x), x2 = fmaxf(x2, p.x), y1 = fminf(y1, p.y), y2 = fmaxf(y2, p.y);
  }
  return {maxI(0, static_cast<int>(x1) - 4), maxI(0, static_cast<int>(y1) - 4),
          minI(479, static_cast<int>(x2) + 4), minI(479, static_cast<int>(y2) + 4)};
}

// One piece of trail between distances a and b. p = 0 is fresh, 1 is gone.
void drawTrail(const Rect& clip, float a, float b, float p) {
  const float ringEnd = kEnter + kRound;
  if (a < kEnter) {  // Flying in, before the ring starts
    const float to = fminf(b, kEnter);
    const Pose from = poseAt(a), end = poseAt(to - 0.01f);
    drawLine(clip, from.x, from.y, end.x, end.y, 2, mix(colors.accent, colors.bg, p));
    a = to;
  }
  if (a < ringEnd && b > a) {
    const float to = fminf(b, ringEnd);
    drawArc(clip, kOuterR, 2, outerAngle(a), outerAngle(to), mix(colors.accent, colors.dim, p));
    a = to;
  }
  if (b - a < 0.5f || p >= 1) return;
  const lv_color_t c = mix(colors.accent, colors.bg, p);
  const int n = static_cast<int>((b - a) / 5) + 1;
  Pose from = poseAt(a);
  for (int i = 1; i <= n; i++) {
    const Pose to = poseAt(a + (b - a) * i / n);
    drawLine(clip, from.x, from.y, to.x, to.y, 2, c);
    from = to;
  }
}

// Draws everything that is in the canvas again inside `r`, for time t.
void repaint(const Rect& r, float t) {
  if (r.empty()) return;
  const lv_color_t bg = hex(colors.bg);
  for (int y = r.y1; y <= r.y2; y++) lv_color_fill(canvas + y * 480 + r.x1, bg, r.x2 - r.x1 + 1);

  const int tick = static_cast<int>(t / kTick);
  const float s = distanceAt(t);
  const float cooled = fminf(pieceStart(tick - kTrailPieces + 1), kEnter + kRound);
  if (cooled > kEnter) drawArc(r, kOuterR, 2, 180, outerAngle(cooled), hex(colors.dim));
  for (int age = kTrailPieces - 1; age >= 0; age--) {
    const float a = pieceStart(tick - age);
    const float b = age == 0 ? s : pieceStart(tick - age + 1);
    const Rect box = pieceRect(a, b);
    if (box.x1 > r.x2 || box.x2 < r.x1 || box.y1 > r.y2 || box.y2 < r.y1) continue;
    drawTrail(r, a, b, static_cast<float>(age) / kTrailPieces);
  }
  for (const Bloom& b : blooms) {
    if (b.open <= 0) continue;
    drawArc(r, b.r, b.width, b.angle - b.open, b.angle + b.open, hex(colors.dim));
    if (b.glow >= 3) continue;
    const lv_color_t c = mix(colors.accent, colors.dim, b.glow / 3.0f);
    const float len = fminf(kGlowDeg, b.open);
    drawArc(r, b.r, 2, b.angle + b.open - len, b.angle + b.open, c);
    drawArc(r, b.r, 2, b.angle - b.open, b.angle - b.open + len, c);
  }
}

void refresh(const Rect& r, float t) {
  if (r.empty()) return;
  repaint(r, t);
  const lv_area_t area = {static_cast<lv_coord_t>(r.x1), static_cast<lv_coord_t>(r.y1),
                          static_cast<lv_coord_t>(r.x2), static_cast<lv_coord_t>(r.y2)};
  lv_obj_invalidate_area(background, &area);
}

void refreshArc(float r, float a, float b, float t) {
  constexpr float kStep = 24;  // Short pieces keep the boxes small
  const int n = static_cast<int>((b - a) / kStep) + 1;
  for (int i = 0; i < n; i++) {
    refresh(arcRect(r, a + (b - a) * i / n, a + (b - a) * (i + 1) / n), t);
  }
}

void canvasFrame(float t) {
  const int tick = static_cast<int>(t / kTick);

  // Inner rings first: repaint() needs their new state.
  struct Change {
    float from, to;
  } changes[2] = {};
  for (int i = 0; i < 2; i++) {
    Bloom& b = blooms[i];
    const float open = openAt(b, t);
    const int glow = glowAt(b, t);
    if (open != b.open || glow != b.glow) {
      changes[i] = {fmaxf(0, fminf(b.open, open) - kGlowDeg - 1), open};
    }
    b.open = open;
    b.glow = glow;
  }

  if (tick != lastTick) {
    // All trail pieces get another shade, plus one that has just gone cold.
    const int first = lastTick < 0 ? tick - kTrailPieces : minI(lastTick, tick - 1) - kTrailPieces + 1;
    for (int k = maxI(first, tick - 11); k <= tick; k++) {
      const float a = pieceStart(k), b = k == tick ? distanceAt(t) : pieceStart(k + 1);
      if (b - a > 0.1f) refresh(pieceRect(a, b), t);
    }
  } else {
    refresh(pieceRect(distanceAt(lastT) - 3, distanceAt(t)), t);
  }
  for (int i = 0; i < 2; i++) {
    if (changes[i].to <= 0) continue;
    const Bloom& b = blooms[i];
    refreshArc(b.r, b.angle + changes[i].from, b.angle + changes[i].to, t);
    refreshArc(b.r, b.angle - changes[i].to, b.angle - changes[i].from, t);
  }
  lastTick = tick;
}

// ------------------------------------------------------------ lv objects ----

lv_obj_t* outerArc = nullptr;
lv_obj_t* trailArcs[kTrailPieces] = {};
lv_obj_t* trailLines[kTrailPieces] = {};
lv_point_t trailPoints[kTrailPieces][kPiecePoints];
lv_obj_t* ringArcs[2] = {};
lv_obj_t* glowArcs[2][2] = {};

lv_obj_t* createArc(float r, int width, uint32_t color) {
  lv_obj_t* arc = lv_arc_create(lv_scr_act());
  lv_obj_remove_style_all(arc);
  const int size = static_cast<int>(2 * r + width);
  lv_obj_set_size(arc, size, size);
  lv_obj_align(arc, LV_ALIGN_CENTER, 0, 0);
  lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_arc_set_rotation(arc, 270);  // 0 degrees is north
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, hex(color), LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, false, LV_PART_INDICATOR);
  lv_obj_add_flag(arc, LV_OBJ_FLAG_HIDDEN);
  return arc;
}

int wrap(float a) {
  int v = static_cast<int>(floorf(a + 0.5f)) % 360;
  return v < 0 ? v + 360 : v;
}

void setArc(lv_obj_t* arc, float a, float b) {
  if (b - a < 0.5f) {
    lv_obj_add_flag(arc, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_clear_flag(arc, LV_OBJ_FLAG_HIDDEN);
  if (b - a >= 359.5f) {
    lv_arc_set_angles(arc, 0, 360);
  } else {
    lv_arc_set_angles(arc, wrap(a), wrap(b));
  }
}

void createArcObjects() {
  outerArc = createArc(kOuterR, 2, colors.dim);
  for (int i = 0; i < kTrailPieces; i++) {
    trailArcs[i] = createArc(kOuterR, 2, colors.accent);
    trailLines[i] = lv_line_create(lv_scr_act());
    lv_obj_set_style_line_width(trailLines[i], 2, 0);
    lv_obj_add_flag(trailLines[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < 2; i++) {
    ringArcs[i] = createArc(blooms[i].r, blooms[i].width, colors.dim);
    for (int k = 0; k < 2; k++) glowArcs[i][k] = createArc(blooms[i].r, 2, colors.accent);
  }
}

void arcObjectsFrame(float t) {
  const int tick = static_cast<int>(t / kTick);
  const float s = distanceAt(t), ringEnd = kEnter + kRound;
  if (tick != lastTick) {
    const float cooled = fminf(pieceStart(tick - kTrailPieces + 1), ringEnd);
    if (cooled > kEnter) setArc(outerArc, 180, outerAngle(cooled));
  }
  // Object i holds the piece of tick i, i + 6, and so on. The short straight
  // piece from flying in is left out here.
  for (int age = kTrailPieces - 1; age >= 0; age--) {
    if (tick == lastTick && age > 0) continue;
    const int piece = tick - age;
    if (piece < 0) continue;
    const int slot = piece % kTrailPieces;
    const float a = fmaxf(pieceStart(piece), kEnter);
    const float b = age == 0 ? s : pieceStart(piece + 1);
    const float p = static_cast<float>(age) / kTrailPieces;
    const float to = fminf(b, ringEnd);
    if (a < ringEnd && to > a) {
      lv_obj_set_style_arc_color(trailArcs[slot], mix(colors.accent, colors.dim, p), LV_PART_INDICATOR);
      setArc(trailArcs[slot], outerAngle(a), outerAngle(to));
    } else {
      lv_obj_add_flag(trailArcs[slot], LV_OBJ_FLAG_HIDDEN);
    }
    const float from = fmaxf(a, ringEnd);
    if (b - from > 0.5f) {
      for (int i = 0; i < kPiecePoints; i++) {
        const Pose q = poseAt(from + (b - from) * i / (kPiecePoints - 1));
        trailPoints[slot][i] = {static_cast<lv_coord_t>(q.x + 0.5f), static_cast<lv_coord_t>(q.y + 0.5f)};
      }
      lv_obj_clear_flag(trailLines[slot], LV_OBJ_FLAG_HIDDEN);
      lv_line_set_points(trailLines[slot], trailPoints[slot], kPiecePoints);
      lv_obj_set_style_line_color(trailLines[slot], mix(colors.accent, colors.bg, p), 0);
    } else {
      lv_obj_add_flag(trailLines[slot], LV_OBJ_FLAG_HIDDEN);
    }
  }
  for (int i = 0; i < 2; i++) {
    Bloom& b = blooms[i];
    const float open = openAt(b, t);
    const int glow = glowAt(b, t);
    if (open == b.open && glow == b.glow) continue;
    if (open != b.open) setArc(ringArcs[i], b.angle - open, b.angle + open);
    const float len = glow >= 3 ? 0 : fminf(kGlowDeg, open);
    setArc(glowArcs[i][0], b.angle + open - len, b.angle + open);
    setArc(glowArcs[i][1], b.angle - open, b.angle - open + len);
    if (glow != b.glow) {
      for (lv_obj_t* arc : glowArcs[i]) {
        lv_obj_set_style_arc_color(arc, mix(colors.accent, colors.dim, glow / 3.0f), LV_PART_INDICATOR);
      }
    }
    b.open = open;
    b.glow = glow;
  }
  lastTick = tick;
}

// -------------------------------------------------------------- airplane ----

int lastSprite = -1;

void createAirplane() {
  airplane = lv_img_create(lv_scr_act());
  lastSprite = -1;
  if (method == Method::LiveTurn) {
    for (int i = 0; i < kLiveSpriteCount; i++) {
      lv_img_dsc_t& d = liveDsc[i];
      d = {};
      d.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
      d.header.w = d.header.h = kLiveSprites[i].size;
      d.data_size = d.header.w * d.header.h * 3;
      d.data = bench_sprites + kLiveSprites[i].offset;
    }
    return;
  }
  airplaneDsc = {};
  airplaneDsc.header.cf = LV_IMG_CF_INDEXED_4BIT;
  airplaneDsc.data = spriteRam;
}

int findSprite(int size, int heading5) {
  for (int i = 0; i < kSpriteCount; i++) {
    if (kSprites[i].size == size && kSprites[i].heading5 == heading5) return i;
  }
  return -1;
}

void airplaneFrame(float t) {
  const float s = distanceAt(t);
  const Pose p = poseAt(s);
  const int size = sizeAt(s);
  const int x = static_cast<int>(floorf(p.x + 0.5f)) - size / 2;
  const int y = static_cast<int>(floorf(p.y + 0.5f)) - size / 2;
  const int heading5 = static_cast<int>(floorf(p.heading / 5 + 0.5f)) % 72;

  if (method == Method::LiveTurn) {
    for (int i = 0; i < kLiveSpriteCount; i++) {
      if (kLiveSprites[i].size != size || i == lastSprite) continue;
      lv_img_set_src(airplane, &liveDsc[i]);
      lv_img_set_pivot(airplane, size / 2, size / 2);
      lastSprite = i;
    }
    lv_img_set_angle(airplane, static_cast<int16_t>(p.heading * 10) % 3600);
    lv_obj_set_pos(airplane, x, y);
    return;
  }

  // Blinking lights and night are only another palette for the same pixels.
  const bool lights = static_cast<int>(t / kTick) % 8 < 3;
  const int sprite = findSprite(size, heading5);
  const int key = sprite * 2 + (lights || night ? 1 : 0);
  if (sprite >= 0 && key != lastSprite) {
    const uint8_t* palette = night ? kPaletteNight : lights ? kPaletteDay : kPaletteDayLightsOff;
    memcpy(spriteRam, palette, 64);
    memcpy(spriteRam + 64, bench_sprites + kSprites[sprite].offset, size * size / 2);
    airplaneDsc.header.w = airplaneDsc.header.h = size;
    airplaneDsc.data_size = 64 + size * size / 2;
    lv_img_set_src(airplane, &airplaneDsc);
    lv_obj_invalidate(airplane);
    lastSprite = key;
  }
  lv_obj_set_pos(airplane, x, y);
}

// ------------------------------------------------------------------ text ----

lv_obj_t* createLabel(const char* text, const lv_font_t* font, int y) {
  lv_obj_t* label = lv_label_create(lv_scr_act());
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
  lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
  return label;
}

float quarter(float p) { return floorf(clamp01(p) * 4 + 0.5f) / 4; }

// Fades in steps of a quarter, by color and without transparency.
void labelFrame(lv_obj_t* label, uint32_t color, float p) {
  if (p <= 0) {
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const lv_color_t c = mix(colors.bg, color, p);
  if (lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) lv_obj_clear_flag(label, LV_OBJ_FLAG_HIDDEN);
  if (lv_obj_get_style_text_color(label, 0).full != c.full) lv_obj_set_style_text_color(label, c, 0);
}

// ----------------------------------------------------------------- sweep ----

constexpr float kSweepSpeed = 194;  // Degrees per second
float sweepAngle(float t) { return 66 + kSweepSpeed * (t - 1); }
float sweepFade(float t) { return quarter((t - 1.08f) / 0.25f); }

void sweepFrame(float t) {
  const float now = sweepAngle(t);
  const float before = lastT < 0 ? now : sweepAngle(lastT);
  if (now == before && lastT >= 0) return;
  // The fan between the last old line and the first new one, cut in rings.
  constexpr float kEdges[] = {0, 36, 72, 108, 144, 181};
  constexpr int kLines = 4;
  constexpr float kBehind = 7;
  const float a = before - kBehind * (kLines - 1) - 1, b = now + 1;
  static const float kShade[kLines] = {0, 0.4f, 0.65f, 0.85f};
  const float fade = sweepFade(t);
  for (int i = 0; i < 5; i++) {
    const Rect in = arcRect(kEdges[i], a, b), out = arcRect(kEdges[i + 1], a, b);
    const Rect r = {minI(in.x1, out.x1), minI(in.y1, out.y1), maxI(in.x2, out.x2), maxI(in.y2, out.y2)};
    const lv_color_t bg = hex(colors.bg);
    for (int y = r.y1; y <= r.y2; y++) lv_color_fill(canvas + y * 480 + r.x1, bg, r.x2 - r.x1 + 1);
    const lv_area_t area = {static_cast<lv_coord_t>(r.x1), static_cast<lv_coord_t>(r.y1),
                            static_cast<lv_coord_t>(r.x2), static_cast<lv_coord_t>(r.y2)};
    lv_obj_invalidate_area(background, &area);
  }
  const Rect all = {0, 0, 479, 479};
  for (int k = kLines - 1; k >= 0; k--) {
    if (night && k > 0) continue;
    const float th = rad(now - kBehind * k);
    const lv_color32_t c32 = {.full = lv_color_to32(mix(colors.accent, colors.bg, kShade[k]))};
    const uint32_t shade = (c32.ch.red << 16) | (c32.ch.green << 8) | c32.ch.blue;
    drawLine(all, kCenter, kCenter, kCenter + kOuterR * sinf(th), kCenter - kOuterR * cosf(th), 2,
             mix(shade, colors.bg, fade));
  }
}

}  // namespace

void sceneBegin(Method m, bool atNight, lv_color_t* buffer, uint8_t* spriteBuffer) {
  method = m;
  night = atNight;
  colors = night ? kNight : kDay;
  canvas = buffer;
  spriteRam = spriteBuffer;
  lastT = -1;
  lastTick = -1;
  // At night only the second ring opens: the first one starts too late to show.
  blooms[0] = {134.5f, 1, 241, night ? 99 : 2.12f, 0, 0};
  blooms[1] = {89.5f, 1, 281, 2.26f, 0, 0};

  lv_obj_t* screen = lv_scr_act();
  lv_obj_clean(screen);
  lv_obj_set_style_bg_color(screen, hex(colors.bg), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

  if (method != Method::ArcObjects) {
    lv_color_fill(canvas, hex(colors.bg), 480 * 480);
    backgroundDsc = {};
    backgroundDsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    backgroundDsc.header.w = backgroundDsc.header.h = 480;
    backgroundDsc.data_size = kSceneBufferBytes;
    backgroundDsc.data = reinterpret_cast<const uint8_t*>(canvas);
    background = lv_img_create(screen);
    lv_img_set_src(background, &backgroundDsc);
    lv_obj_set_pos(background, 0, 0);
  } else {
    createArcObjects();
  }
  nameLabel = createLabel("Flight Radar", &font_space_grotesk_600_26, method == Method::Sweep ? 318 : 207);
  greetingLabel = createLabel("Welkom, Zo\xC3\xAB", &font_inter_600_18, 245);
  if (method != Method::Sweep) createAirplane();
}

void sceneFrame(float t) {
  if (method == Method::Sweep) {
    sweepFrame(t);
    labelFrame(nameLabel, colors.name, quarter((t - 0.1f) / 0.3f));
    lastT = t;
    return;
  }
  if (method == Method::ArcObjects) {
    arcObjectsFrame(t);
  } else {
    canvasFrame(t);
  }
  airplaneFrame(t);
  const float out = quarter((t - 1.85f) / 0.25f);
  labelFrame(nameLabel, colors.name, quarter((t - 0.55f) / 0.3f) - out);
  labelFrame(greetingLabel, colors.greeting, quarter((t - 0.65f) / 0.3f) - out);
  lastT = t;
}

void sceneEnd() {
  lv_obj_clean(lv_scr_act());
  background = airplane = nameLabel = greetingLabel = nullptr;
}
