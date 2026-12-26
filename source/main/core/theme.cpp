// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "theme.h"
#include <algorithm>
#include <math.h>
#include "model.h"

Palette pal;
static int chosen = 0;

static Palette themes[THEMES] = {
    // bg       card      ink       dim       faint     amber     cyan      green     red       dome      outline
    {0x000000, 0x0A0F20, 0xF2F1EA, 0x98A2C0, 0x3A4467, 0xFFC45C, 0x7FD6E8, 0x8BD8A0, 0xFF7B6B, 0x050914, false},
    {0x080C1C, 0x141B33, 0xF2F1EA, 0x98A2C0, 0x3A4467, 0xFFC45C, 0x7FD6E8, 0x8BD8A0, 0xFF7B6B, 0x101A3A, false},
    {0x2559B8, 0x153C86, 0xFFFFFF, 0xD3E2FF, 0x7DA2E6, 0xFFD978, 0xA8F0FF, 0xA9F5BF, 0xFFB9AE, 0x153C86, false},
    {0x000000, 0x000000, 0xFF2A1A, 0xB01C10, 0x501008, 0xFF2A1A, 0xFF2A1A, 0xFF2A1A, 0xFF2A1A, 0x000000, true},
    {0x000000, 0x0A1A0A, 0x66FF66, 0x4CBF4C, 0x245A24, 0x66FF66, 0x66FF66, 0x66FF66, 0x66FF66, 0x0A1A0A, false},
    {},  // custom, filled in by uiCustom
};

void uiTheme(int n) {
  chosen = n < 0 || n >= THEMES ? 0 : n;
  pal = themes[chosen];
}

void usePalette(bool red) { pal = themes[red ? T_RED : chosen]; }

// Night mode, or a custom style with only red in it
bool themeIsRed() {
  const auto otherLight = [](Color c) { return std::max(c >> 8 & 255, c & 255); };
  const Palette &t = themes[chosen];
  return t.ink >> 16 >= 0x80 && otherLight(t.ink) <= 0x40 && otherLight(t.bg) <= 0x18;
}

uint32_t themeColor(int n, bool text) { return text ? themes[n].ink : themes[n].bg; }

static Color mix(Color a, Color b, int percent) {
  Color out = 0;
  for (int shift = 0; shift < 24; shift += 8) {
    int x = a >> shift & 255, y = b >> shift & 255;
    out |= (Color)(x + (y - x) * percent / 100) << shift;
  }
  return out;
}

void uiCustom(uint32_t bg, uint32_t text) {
  Color t = hsvRgb(readable(rgbHsv(bg), rgbHsv(text)));  // never leave the clock unreadable
  Color card = mix(bg, t, 10);
  themes[T_CUSTOM] = {bg, card, t, mix(bg, t, 78), mix(bg, t, 38), t, t, t, t, card, false};
}

uint32_t hsvRgb(const Hsv &c) {
  float h = c.h * 6, f = h - (int)h;
  float p = c.v * (1 - c.s), q = c.v * (1 - c.s * f), t = c.v * (1 - c.s * (1 - f));
  float r, g, b;
  switch ((int)h % 6) {
    case 0: r = c.v, g = t, b = p; break;
    case 1: r = q, g = c.v, b = p; break;
    case 2: r = p, g = c.v, b = t; break;
    case 3: r = p, g = q, b = c.v; break;
    case 4: r = t, g = p, b = c.v; break;
    default: r = c.v, g = p, b = q;
  }
  auto byte = [](float x) { return (uint32_t)(x * 255 + .5f); };
  return byte(r) << 16 | byte(g) << 8 | byte(b);
}

Hsv rgbHsv(uint32_t c) {
  float r = (c >> 16 & 255) / 255.f, g = (c >> 8 & 255) / 255.f, b = (c & 255) / 255.f;
  float hi = std::max({r, g, b}), range = hi - std::min({r, g, b});
  Hsv out = {0, hi > 0 ? range / hi : 0, hi};
  if (range > 0) {
    float h = hi == r ? (g - b) / range : hi == g ? 2 + (b - r) / range : 4 + (r - g) / range;
    out.h = (h < 0 ? h + 6 : h) / 6;
  }
  return out;
}

static float luminance(uint32_t c) {
  static const float WEIGHT[] = {.0722f, .7152f, .2126f};  // blue, green, red
  float sum = 0;
  for (int k = 0; k < 3; k++) {
    float v = (c >> k * 8 & 255) / 255.f;
    sum += WEIGHT[k] * (v <= .03928f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f));
  }
  return sum;
}

float contrast(uint32_t a, uint32_t b) {
  float x = luminance(a), y = luminance(b);
  return (std::max(x, y) + .05f) / (std::min(x, y) + .05f);
}

Hsv readable(const Hsv &bg, const Hsv &t) {
  uint32_t back = hsvRgb(bg);
  auto ok = [&](const Hsv &c) { return contrast(back, hsvRgb(c)) >= MIN_CONTRAST; };
  if (ok(t)) return t;
  // walk lighter (then paler) and darker in small steps, keep the hue, and take whichever gets there first
  for (int i = 1; i <= 200; i++) {
    float step = i * .01f;
    Hsv up = t, down = t;
    up.v = t.v + step;
    if (up.v > 1) {
      up.s = std::max(0.f, t.s - (up.v - 1));
      up.v = 1;
    }
    down.v = std::max(0.f, t.v - step);
    if (ok(up)) return up;
    if (ok(down)) return down;
  }
  return {0, 0, contrast(back, 0xFFFFFF) > contrast(back, 0) ? 1.f : 0.f};
}
