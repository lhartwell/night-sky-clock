// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "draw.h"
#include <algorithm>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

uint16_t *fb;

static inline uint16_t to565(int r, int g, int b) { return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; }
static inline uint16_t to565(Color c) { return to565(c >> 16, c >> 8 & 255, c & 255); }

// Mixes color c into one pixel. alpha 0 = leave it, 255 = replace it
static inline void plot(int x, int y, Color c, int alpha) {
  if ((unsigned)x >= W || (unsigned)y >= W || alpha <= 0) return;
  uint16_t &p = fb[y * W + x];
  if (alpha >= 255) {
    p = to565(c);
    return;
  }
  auto blend = [alpha](int from, int to) { return from + (to - from) * alpha / 255; };
  p = to565(blend((p >> 11) * 255 / 31, c >> 16), blend((p >> 5 & 63) * 255 / 63, c >> 8 & 255),
            blend((p & 31) * 255 / 31, c & 255));
}

// How much of a pixel a shape covers, 0..255, from the distance between the pixel and the shape's edge
static inline int coverage(float d) { return d <= -.5f ? 255 : d >= .5f ? 0 : (int)((.5f - d) * 255); }

// Fills a shape with no dents, given the distance from any pixel to its edge (negative inside). In every row the inside
// is one solid run, so only the soft pixels at its two ends need the distance worked out.
template <class Distance>
static void fillShape(int x0, int y0, int x1, int y1, Color c, Distance distance) {
  x0 = std::max(x0, 0), y0 = std::max(y0, 0), x1 = std::min(x1, W - 1), y1 = std::min(y1, W - 1);
  const uint16_t solid = to565(c);
  for (int y = y0; y <= y1; y++) {
    int left = x0, right = x1, a;
    for (; left <= right && (a = coverage(distance(left, y))) < 255; left++) plot(left, y, c, a);
    for (; right > left && (a = coverage(distance(right, y))) < 255; right--) plot(right, y, c, a);
    if (left <= right) std::fill(fb + y * W + left, fb + y * W + right + 1, solid);
  }
}

void clear(Color c) { std::fill(fb, fb + W * W, to565(c)); }

void redden() {
  for (uint16_t *p = fb; p < fb + W * W; p++) {
    int brightest = std::max({*p >> 11, (*p >> 5 & 63) >> 1, *p & 31});
    *p = (brightest * 7 / 8) << 11;
  }
}

void block(int x, int y, int w, int h, Color c) {
  for (int row = y; row < y + h; row++) std::fill(fb + row * W + x, fb + row * W + x + w, to565(c));
}

void disc(float x, float y, float r, Color c) {
  fillShape(x - r - 1, y - r - 1, x + r + 1, y + r + 1, c,
            [=](int i, int j) { return sqrtf((i - x) * (i - x) + (j - y) * (j - y)) - r; });
}

void ring(float x, float y, float r, float width, Color c) {
  for (int j = y - r - width; j <= y + r + width; j++)
    for (int i = x - r - width; i <= x + r + width; i++)
      plot(i, j, c, coverage(fabsf(sqrtf((i - x) * (i - x) + (j - y) * (j - y)) - r) - width / 2));
}

void line(float x0, float y0, float x1, float y1, float width, Color c) {
  float dx = x1 - x0, dy = y1 - y0, length2 = std::max(dx * dx + dy * dy, 1e-6f);
  fillShape(fminf(x0, x1) - width - 1, fminf(y0, y1) - width - 1, fmaxf(x0, x1) + width + 1, fmaxf(y0, y1) + width + 1,
            c, [=](int i, int j) {
              float t = std::clamp(((i - x0) * dx + (j - y0) * dy) / length2, 0.f, 1.f);  // nearest point on the line
              float a = i - x0 - t * dx, b = j - y0 - t * dy;
              return sqrtf(a * a + b * b) - width / 2;
            });
}

void roundRect(int x, int y, int w, int h, float r, Color c) {
  float cx = x + w / 2.f - .5f, cy = y + h / 2.f - .5f;
  fillShape(x, y, x + w - 1, y + h - 1, c, [=](int i, int j) {
    float a = fabsf(i - cx) - (w / 2.f - r), b = fabsf(j - cy) - (h / 2.f - r);
    return (a > 0 && b > 0 ? sqrtf(a * a + b * b) : fmaxf(a, b)) - r;
  });
}

void card(int x, int y, int w, int h, float r) {
  roundRect(x, y, w, h, r, pal.outline ? pal.faint : pal.card);
  if (pal.outline) roundRect(x + 1, y + 1, w - 2, h - 2, r - 1, pal.bg);
}

void crescent(float x, float y, float r, Color c) {
  for (int j = y - r - 1; j <= y + r + 1; j++)
    for (int i = x - r - 1; i <= x + r + 1; i++) {
      float outer = sqrtf((i - x) * (i - x) + (j - y) * (j - y)) - r;
      float bite = r * .85f - sqrtf((i - x - r * .5f) * (i - x - r * .5f) + (j - y + r * .35f) * (j - y + r * .35f));
      plot(i, j, c, coverage(fmaxf(outer, bite)));
    }
}

void moonDisc(float cx, float cy, float r, double elongation, bool southern, float bright) {
  const float k = cosf(elongation * 0.017453292519943295), flip = southern ? -1 : 1;  // seen upside down from the south
  const bool waxing = elongation < 180, big = r > 30;
  auto texel = [](float v) { return std::clamp((int)((v + 1) * .5f * MOONN), 0, MOONN - 1); };
  for (int j = cy - r - 1; j <= cy + r + 1; j++)
    for (int i = cx - r - 1; i <= cx + r + 1; i++) {
      float x = (i - cx) / r * flip, y = (j - cy) / r * flip, edge = (sqrtf(x * x + y * y) - 1) * r;
      if (edge >= .5f) continue;
      // lit on the sunny side of the terminator, which is half an ellipse
      float terminator = k * sqrtf(fmaxf(0, 1 - y * y));
      float lit = std::clamp(((waxing ? x : -x) - terminator) * r / (big ? 5.f : 1.4f) + .5f, 0.f, 1.f);
      float ground = MOON[texel(y) * MOONN + texel(x)] / 255.f;
      if (r < 30) ground = std::min(1.f, .55f + ground * .5f);  // when it is small, detail would only look like dirt
      float v = std::min(1.f, ground * (lit * .93f + .10f)) * bright;
      plot(i, j, (int)(v * 255) << 16 | (int)(v * 250) << 8 | (int)(v * 232 + (1 - lit) * 8), coverage(edge));
    }
}

// ---- text. Widths are kept in quarter pixels, so that long lines do not drift
static const Glyph &glyphOf(const Font &f, char c) { return f.glyphs[(uint8_t)c & 127]; }

int textWidth(const Font &f, const char *s) {
  int quarters = 0;
  for (; *s; s++) quarters += glyphOf(f, *s).advance4;
  return (quarters + 2) / 4;
}

int text(const Font &f, int x, int y, const char *s, Color c, Align a) {
  if (a != LEFT) x -= a == CENTER ? textWidth(f, s) / 2 : textWidth(f, s);
  int quarters = x * 4;
  for (; *s; s++) {
    const Glyph &g = glyphOf(f, *s);
    const uint8_t *alpha = f.bits + g.offset;
    int left = (quarters + 2) / 4 + g.x, top = y - f.ascent + g.y;
    for (int j = 0; j < g.h; j++)
      for (int i = 0; i < g.w; i++) plot(left + i, top + j, c, *alpha++);
    quarters += g.advance4;
  }
  return quarters / 4;
}

void textFit(const Font &f, int x, int y, const char *s, Color c, int maxWidth, Align a) {
  char b[52];
  int n = snprintf(b, 48, "%s", s);
  if (textWidth(f, b) > maxWidth) {
    n = std::min(n, 47);
    while (n > 1) {
      strcpy(b + n, "...");
      if (textWidth(f, b) <= maxWidth) break;
      do b[--n] = 0;
      while (n > 1 && b[n - 1] == ' ');
    }
  }
  text(f, x, y, b, c, a);
}

int textf(const Font &f, int x, int y, Color c, Align a, const char *fmt, ...) {
  char b[80];
  va_list args;
  va_start(args, fmt);
  vsnprintf(b, sizeof b, fmt, args);
  va_end(args);
  return text(f, x, y, b, c, a);
}
