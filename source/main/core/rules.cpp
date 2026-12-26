// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "rules.h"
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "timetext.h"

const char *const SKY_NAMES[SKY_PAGES] = {
    "Clock",         "Great ISS flyover", "ISS flyovers", "Weather",         "Moon",
    "Scope tonight", "Coming up",      "Planets",      "Rocket launches", "Launch scoreboard"};
const char *const STYLE_NAMES[THEMES] = {"Black", "Dark blue", "Sky blue", "Night mode (red)", "Green", "Custom"};
const char *const REPEAT_NAMES[REPEATS] = {"Every day", "Weekdays", "Weekends", "Once"};
const char *const ALARM_SOUND_NAMES[ALARM_STYLES] = {"Beeps",     "Chime",   "Bell",      "Gentle rise", "Buzzer",
                                                     "Satellite", "Twinkle", "Countdown", "Deep space"};
const char *const ALERT_SOUND_NAMES[ALERT_SOUNDS] = {"Chime",   "Beep",      "Satellite",
                                                     "Twinkle", "Countdown", "Deep space"};
const char *const ALARM_TEXTS[ALARM_MSGS] = {"Alarm",   "Time to stop working", "Take a break", "Time for bed",
                                             "Wake up", "Go look up!"};
const char *const KIND_NAMES[KINDS] = {"Nebulae",           "Galaxies",          "Open clusters",
                                       "Globular clusters", "Planetary nebulae", "Double stars and star groups"};

const char *weatherName(int code) {  // the World Meteorological Organization's weather codes
  switch (code) {
    case 0: return "Clear";
    case 1: return "Mostly clear";
    case 2: return "Partly cloudy";
    case 3: return "Cloudy";
    case 45:
    case 48: return "Foggy";
    case 51:
    case 53:
    case 55: return "Drizzle";
    case 56:
    case 57:
    case 66:
    case 67: return "Freezing rain";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80:
    case 81: return "Showers";
    case 82: return "Heavy showers";
    case 85:
    case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96:
    case 99: return "Storm, hail";
    default: return "--";
  }
}

const char *phaseName(double e) {
  if (e < 6 || e > 354) return "New Moon";
  if (e < 84) return "Waxing crescent";
  if (e < 96) return "First quarter";
  if (e < 174) return "Waxing gibbous";
  if (e <= 186) return "Full Moon";
  if (e < 264) return "Waning gibbous";
  if (e <= 276) return "Last quarter";
  return "Waning crescent";
}

// ---- pages
bool pageOn(int mask, int page) { return page <= 0 || page >= SKY_PAGES || mask >> page & 1; }

static int step(int page, int dir, int mask, int count) {
  do page = (page + dir + count) % count;
  while (!pageOn(mask, page));
  return page;
}

int pageStep(int page, int dir, int mask) { return step(page, dir, mask, P_COUNT); }
int skyStep(int page, int dir, int mask) { return step(page, dir, mask, SKY_PAGES); }

int touchSwipe(int page, int x0, int x1) {
  int moved = x1 - x0, need = page == P_CHIME ? 90 : 40;  // a tap does something there, so a swipe must be deliberate
  return moved <= -need ? 1 : moved >= need ? -1 : 0;
}

bool chimeHit(int page, int x, int y) { return page == P_CLOCK ? x >= 160 && y < 46 : page == P_CHIME && y >= 36; }

bool listHit(int page, int y) { return (page == P_TONIGHT || page == P_EVENTS) && y >= 36 && y < 228; }

// ---- flyovers
constexpr double SAME_PASS = 1500;  // two times this close, in seconds, are the same flyover

static bool samePass(const Pick &p, double t) { return fabs((double)p.t - t) < SAME_PASS; }

int pickGet(const Picks &k, double t) {
  for (int i = 0; i < k.count; i++)
    if (samePass(k.list[i], t)) return k.list[i].on;
  return -1;
}

void pickSet(Picks &k, double t, bool on, double now) {
  int kept = 0;
  for (int i = 0; i < k.count; i++)
    if (k.list[i].t > now - 2 * HOUR && !samePass(k.list[i], t) && kept < MAXP - 1) k.list[kept++] = k.list[i];
  k.list[kept] = {(uint32_t)t, on};
  k.count = kept + 1;
}

bool passOn(const Alerts &a, const Pass &p) {
  int pick = pickGet(a.picks, p.peak);
  return pick < 0 ? p.good && a.autoGood : pick == 1;
}

int markGood(Pass *p, int n, const Limits &l, double now) {
  int next = -1;
  for (int i = 0; i < n; i++) {
    p[i].good = passGood(p[i], l);
    if (next < 0 && p[i].good && p[i].end > now) next = i;
  }
  return next;
}

int cloudAt(const Weather &w, double t) {
  if (!w.ok) return -1;
  int cloud = -1;
  double nearest = 1.5 * HOUR;
  for (int i = 0; i < w.hourCount; i++) {
    double d = fabs((double)w.hours[i].t - t);
    if (d < nearest) {
      nearest = d;
      cloud = w.hours[i].cloud;
    }
  }
  return cloud;
}

// ---- sounds
bool quietNow(const Quiet &q, double now) {
  if (q.off || now < q.until) return true;
  if (!q.nightly || q.from == q.to) return false;
  int h = localTime(now).tm_hour;
  return q.from < q.to ? h >= q.from && h < q.to : h >= q.from || h < q.to;
}

void quietText(const Quiet &q, double now, bool h24, char *out) {
  if (q.off)
    strcpy(out, "Flyover sounds are off");
  else if (now < q.until)
    sprintf(out, "Chime off until %s", timeText(q.until - 30, h24).s);
  else if (quietNow(q, now))
    sprintf(out, "Chime off until %s", hourText(q.to, h24).s);
  else
    strcpy(out, "Chime is on");
}

bool alarmNow(const Alarm &a, const struct tm &m) {
  if (!a.on || m.tm_hour != a.hour || m.tm_min != a.minute) return false;
  bool weekend = m.tm_wday == 0 || m.tm_wday == 6;
  return a.repeat == R_WEEKDAYS ? !weekend : a.repeat == R_WEEKENDS ? weekend : true;
}

// ---- which way is up
bool tiltSane(float x, float y, float z) {
  float g = sqrtf(x * x + y * y + z * z);
  return g > .6f && g < 1.6f;
}

int tiltDir(float x, float y, float z) {
  float a = fabsf(x), b = fabsf(y), most = std::max(a, b), least = std::min(a, b);
  if (!tiltSane(x, y, z) || most < .45f || least > most * .7f) return -1;
  return b > a ? (y > 0 ? 0 : 2) : (x > 0 ? 3 : 1);
}

uint8_t tiltLearn(uint8_t map, int d, int turn, bool all) {
  for (int i = 0; i < 4; i += all ? 1 : 2) {
    int shift = ((d + i) & 3) * 2;
    map = (map & ~(3 << shift)) | ((turn + i) & 3) << shift;
  }
  return map;
}

bool tiltFeed(Tilt &t, int d, int64_t ms) {
  if (d < 0 || d == t.dir) {
    t.candidate = -1;
  } else if (d != t.candidate) {
    t.candidate = d;
    t.since = ms;
  } else if (ms - t.since >= 700) {
    t.dir = d;
    t.candidate = -1;
    return true;
  }
  return false;
}
