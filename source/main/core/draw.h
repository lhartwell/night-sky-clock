// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Drawing on the picture in memory: smooth shapes, text and the Moon.
#include <stdint.h>
#include "fonts.h"
#include "theme.h"

constexpr int W = 240;  // the screen is 240 x 240
extern uint16_t *fb;    // the picture: one 16-bit color for each pixel, row by row

enum Align { LEFT, CENTER, RIGHT };

void clear(Color c);
void redden();  // turns the finished picture into shades of red, for night vision
void block(int x, int y, int w, int h, Color c);
void disc(float x, float y, float r, Color c);
void ring(float x, float y, float r, float width, Color c);
void line(float x0, float y0, float x1, float y1, float width, Color c);
void roundRect(int x, int y, int w, int h, float r, Color c);
void card(int x, int y, int w, int h, float r = 12);
void crescent(float x, float y, float r, Color c);
void moonDisc(float x, float y, float r, double elongation, bool southern, float bright = 1);

// y is the line the letters stand on. Returns where the text ends
int text(const Font &f, int x, int y, const char *s, Color c, Align a = LEFT);
int textWidth(const Font &f, const char *s);
// the same, but cut short with "..." if it is wider than maxWidth
void textFit(const Font &f, int x, int y, const char *s, Color c, int maxWidth, Align a);
// the same, but filled in like printf
int textf(const Font &f, int x, int y, Color c, Align a, const char *fmt, ...) __attribute__((format(printf, 6, 7)));
