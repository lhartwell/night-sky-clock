// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Colors: the ready-made styles, the custom one, and the math that keeps text readable.
#include <stdint.h>

typedef uint32_t Color;  // 0xRRGGBB

struct Palette {
  Color bg, card, ink, dim, faint, amber, cyan, green, red, dome;
  bool outline;  // draw cards as outlines, for styles where a filled card would not show
};

extern Palette pal;  // the colors in use

void uiTheme(int n);                        // choose a style
void uiCustom(uint32_t bg, uint32_t text);  // set the colors of the custom style
void usePalette(bool red);                  // before drawing: the chosen style, or night mode over it
bool themeIsRed();                          // the chosen style is for night vision: show nothing but red
uint32_t themeColor(int n, bool text);      // a style's background or main text color

struct Hsv {
  float h, s, v;  // each 0..1
};

uint32_t hsvRgb(const Hsv &c);
Hsv rgbHsv(uint32_t c);
constexpr float MIN_CONTRAST = 4.5f;        // the usual accessibility minimum for text
float contrast(uint32_t a, uint32_t b);     // 1 = same, 21 = black on white
Hsv readable(const Hsv &bg, const Hsv &t);  // the nearest text color that can be read on bg
