// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The clock's decisions, with nothing about hardware or drawing in them. The screen and the phone page share these.
#include "model.h"

// names shown on the clock and on the phone page
extern const char *const SKY_NAMES[SKY_PAGES], *const STYLE_NAMES[THEMES], *const ALARM_SOUND_NAMES[ALARM_STYLES],
                                                                               *const ALERT_SOUND_NAMES[ALERT_SOUNDS],
                                                                                   *const ALARM_TEXTS[ALARM_MSGS],
                                                                                       *const REPEAT_NAMES[REPEATS],
                                                                                           *const KIND_NAMES[KINDS];
const char *weatherName(int code);
const char *phaseName(double elongation);

// pages. In a mask, bit n = page n; the clock itself and the last three pages are always on
bool pageOn(int mask, int page);
int pageStep(int page, int dir, int mask);  // next page in the swipe order, skipping hidden ones
int skyStep(int page, int dir, int mask);   // same, but only among the sky pages
int touchSwipe(int page, int x0, int x1);   // 0 = a tap, else the way to turn the page
bool chimeHit(int page, int x, int y);      // was the bell tapped?
bool listHit(int page, int y);              // was a list tapped that has more to show?

// flyovers and their alerts
int markGood(Pass *p, int n, const Limits &l, double now);  // refreshes the good flags, returns the next good one or -1
int pickGet(const Picks &k, double t);                      // -1 no choice made, 0 off, 1 on
void pickSet(Picks &k, double t, bool on, double now);      // also forgets past ones
bool passOn(const Alerts &a, const Pass &p);
int cloudAt(const Weather &w, double t);  // percent, -1 unknown

// sounds
bool quietNow(const Quiet &q, double now);
void quietText(const Quiet &q, double now, bool h24, char *out);
bool alarmNow(const Alarm &a, const struct tm &m);  // true during the minute it should start

// which way is up, from gravity in g along the board's printed X/Y/Z axes: 0..3 quarter turns, -1 flat or unclear
int tiltDir(float x, float y, float z);
bool tiltSane(float x, float y, float z);  // about as strong as gravity
// remember that picture position "turn" is right for side "d". The opposite side follows from it, and with all = true
// the other two do as well
uint8_t tiltLearn(uint8_t map, int d, int turn, bool all);

// waits until a new direction has held steady, so a bump does not flip the picture
struct Tilt {
  int candidate = -1;
  int64_t since = 0;
  int dir = -1;
};
bool tiltFeed(Tilt &t, int d, int64_t ms);
