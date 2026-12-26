// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
// One function for each page. They all draw the same way: a header, a few cards, and lines of text placed by hand.
#include "ui.h"
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"
#include "qr.h"
#include "rules.h"
#include "timetext.h"

#define DEG "\x7f"   // these three letters of the font hold a degree sign,
#define DOT "\x02"   // a middle dot
#define DASH "\x04"  // and a dash
constexpr int MID = W / 2;

// ---- parts that several pages share
static bool onlyRed;            // this picture may have no light in it but red
constexpr float SOFT = .6f;  // big bright shapes glare at night, even in red

static void header(const State &s, const char *title) {
  Label now = s.timeOk ? timeText(s.now - 30, s.h24) : Label{""};
  text(f15, 228, 25, now.s, pal.dim, RIGHT);
  bool tight = 12 + textWidth(f18b, title) > 222 - textWidth(f15, now.s);
  text(tight ? f15b : f18b, 12, 25, title, pal.ink);
}

static void dots(const State &s) {  // which page this is
  int count = 0, k = 0;
  for (int i = 0; i < P_COUNT; i++) count += pageOn(s.pageMask, i);
  for (int i = 0; i < P_COUNT; i++) {
    if (!pageOn(s.pageMask, i)) continue;
    bool here = i == s.page;
    disc(MID + (k++ - (count - 1) / 2.f) * 11, 233, here ? 2.8f : 1.8f, here ? pal.amber : pal.faint);
  }
}

// Which four rows of a long list to show, and "2/5 >" if there are more
struct Pager {
  int count, pages, page;
  Pager(int count, int turned) : count(count), pages((count + 3) / 4), page(pages ? turned % pages : 0) {}
  int first() const { return page * 4; }
  int last() const { return std::min(count, first() + 4); }
  void draw(int x, int y) const {
    if (pages > 1) textf(f13, x, y, pal.cyan, RIGHT, "%d/%d >", page + 1, pages);
  }
};

// An honest word while something is missing: no Wi-Fi, still trying, or the service is down
static const char *waitText(const State &s, int misses, const char *busy, const char *down) {
  return !s.wifiOk ? "No Wi-Fi" : misses >= MISSES_DOWN ? down : busy;
}

// The same, and what to do about it
static void waitBox(const State &s, int y, int misses, const char *busy, const char *down) {
  text(f15b, MID, y, waitText(s, misses, busy, down), pal.ink, CENTER);
  if (s.wifiOk && misses < MISSES_DOWN) return;
  text(f13, MID, y + 20, s.wifiOk ? "Nothing you need to fix." : "Is your router on?", pal.dim, CENTER);
  text(f13, MID, y + 37, s.wifiOk ? "The clock will try again soon." : "The clock keeps trying.", pal.dim, CENTER);
}

static void waitForWeather(const State &s, int y) {
  waitBox(s, y, s.weatherMisses, "Getting the weather...", "Weather service is down");
}

static void waitForOrbit(const State &s) {
  waitBox(s, 105, s.orbitMisses, "Getting the ISS orbit...", "ISS orbit service is down");
}

// ---- icons, drawn around (x, y) at size s
static void cloudIcon(float x, float y, float s, Color c) {
  disc(x - .26f * s, y + .08f * s, .2f * s, c);
  disc(x + .02f * s, y - .06f * s, .28f * s, c);
  disc(x + .29f * s, y + .1f * s, .18f * s, c);
  roundRect(x - .42f * s, y + .04f * s, .86f * s, .25f * s, .12f * s, c);
}

static void sunIcon(float x, float y, float s) {
  disc(x, y, .24f * s, pal.amber);
  for (int i = 0; i < 8; i++) {
    float a = i * .785398f, dx = cosf(a), dy = sinf(a);
    line(x + dx * .34f * s, y + dy * .34f * s, x + dx * .45f * s, y + dy * .45f * s, s * .07f, pal.amber);
  }
}

static void snowflake(float x, float y, float s) {
  float r = .075f * s;
  for (int k = 0; k < 3; k++) {
    float a = k * 1.0472f + .5236f, dx = cosf(a) * r, dy = sinf(a) * r;
    line(x - dx, y - dy, x + dx, y + dy, fmaxf(1.f, .035f * s), pal.ink);
  }
}

static void lightning(float x, float y, float s) {
  line(x + .06f * s, y + .1f * s, x - .08f * s, y + .28f * s, .08f * s, pal.amber);
  line(x - .08f * s, y + .28f * s, x + .08f * s, y + .28f * s, .08f * s, pal.amber);
  line(x + .08f * s, y + .28f * s, x - .05f * s, y + .46f * s, .08f * s, pal.amber);
}

static void weatherIcon(float x, float y, float s, int code, bool day) {
  const Color light = 0xC9D1E3, dark = 0x8E9ABA;
  auto sunOrMoon = [&](float sun, float moonX, float moonY, float size) {
    if (day)
      sunIcon(x - sun * s, y - sun * s, size * s);
    else
      crescent(x - moonX * s, y - moonY * s, .34f * (size * s), 0xE9E4C9);
  };
  if (code <= 1) {
    sunOrMoon(0, 0, 0, 1);
    if (code == 1) cloudIcon(x + .16f * s, y + .24f * s, .5f * s, light);
  } else if (code == 2) {
    sunOrMoon(.14f, .12f, .16f, .85f);
    cloudIcon(x + .06f * s, y + .12f * s, .8f * s, light);
  } else if (code == 3) {
    cloudIcon(x + .12f * s, y - .1f * s, .7f * s, dark);
    cloudIcon(x - .04f * s, y + .08f * s, .85f * s, light);
  } else if (code == 45 || code == 48) {  // fog
    cloudIcon(x, y - .1f * s, .8f * s, light);
    for (int i = 0; i < 2; i++) {
      float shift = i * .08f * s, level = y + (.26f + .14f * i) * s;
      line(x - .32f * s + shift, level, x + .24f * s + shift, level, .06f * s, dark);
    }
  } else if (code >= 95) {
    cloudIcon(x, y - .1f * s, .9f * s, dark);
    lightning(x, y, s);
  } else {  // something falling: rain, snow, or a flake between two drops for freezing rain
    bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
    bool freezing = code == 56 || code == 57 || code == 66 || code == 67;
    cloudIcon(x, y - .1f * s, .9f * s, light);
    for (int i = -1; i <= 1; i++) {
      float cx = x + i * .22f * s, cy = y + .33f * s + (i == 0 ? .06f * s : 0);
      if (snow || (freezing && i == 0))
        snowflake(cx, cy, s);
      else
        line(cx + .04f * s, cy - .08f * s, cx - .04f * s, cy + .08f * s, .07f * s, pal.cyan);
    }
  }
}

static void bellIcon(float x, float y, bool off, Color c, Color behind) {
  disc(x, y - 2, 5.2f, c);
  roundRect(x - 5, y - 2, 11, 7, 1, c);
  line(x - 7, y + 5, x + 7, y + 5, 2, c);
  disc(x, y + 8, 2, c);
  disc(x, y - 8, 1.5f, c);
  if (!off) return;
  line(x - 8, y + 9, x + 9, y - 8, 5, behind);
  line(x - 8, y + 9, x + 9, y - 8, 2, pal.red);
}

static void alarmIcon(float x, float y, Color c) {
  ring(x, y + 1, 6.2f, 1.7f, c);
  line(x, y + 1, x, y - 3, 1.6f, c);
  line(x, y + 1, x + 3, y + 2, 1.6f, c);
  line(x - 7, y - 5, x - 4, y - 8, 2, c);
  line(x + 7, y - 5, x + 4, y - 8, 2, c);
}

static void daylightIcon(float x, float y) {
  for (int k = 0; k < 8; k++) {
    float a = k * .7854f, dx = cosf(a), dy = sinf(a);
    line(x + dx * 5.5f, y + dy * 5.5f, x + dx * 7, y + dy * 7, 1.4f, pal.amber);
  }
  disc(x, y, 3.2f, pal.amber);
}

// Draws the battery with its right edge at x, and returns where the next icon can go
static int batteryIcon(int x, int percent, bool charging) {
  roundRect(x - 22, 13, 20, 11, 2.5f, pal.dim);
  roundRect(x - 21, 14, 18, 9, 2, pal.bg);
  roundRect(x - 1, 16, 2, 5, 1, pal.dim);
  Color c = charging ? pal.green : percent <= 20 ? pal.red : pal.dim;
  roundRect(x - 20, 15, std::max(2, 16 * percent / 100), 7, 1, c);
  x -= 30;
  if (!charging) return x;
  float a = x + 1;
  line(a + 2, 11, a - 3, 19, 2, pal.green);
  line(a - 3, 19, a + 3, 18, 2, pal.green);
  line(a + 3, 18, a - 2, 26, 2, pal.green);
  return x - 12;
}

// ---- the sky map: looking up, so east is on the left
static void dome(const State &s, const TrackPt *track, int n, float cx, float cy, float r, bool live) {
  struct Point {
    float x, y;
  };
  auto place = [=](float alt, float az) {
    float out = r * (90 - alt) / 90, a = az * D2R;
    return Point{cx - out * sinf(a), cy - out * cosf(a)};
  };
  disc(cx, cy, r, pal.dome);
  ring(cx, cy, r, 1.4f, pal.faint);
  ring(cx, cy, r * 50 / 90, 1, 0x26305A);  // 40 degrees up
  disc(cx, cy, 1.2f, pal.faint);
  text(f13, cx, cy - r + 13, "N", pal.dim, CENTER);
  text(f13, cx, cy + r - 4, "S", pal.dim, CENTER);
  text(f13, cx - r + 8, cy + 5, "E", pal.dim, CENTER);
  text(f13, cx + r - 9, cy + 5, "W", pal.dim, CENTER);
  int lastLit = -1;
  for (int i = 0; i < n; i++) {
    if (track[i].lit) lastLit = i;
    if (!i) continue;
    Point a = place(track[i - 1].alt, track[i - 1].az), b = place(track[i].alt, track[i].az);
    line(a.x, a.y, b.x, b.y, track[i].lit ? 2.6f : 1.f, track[i].lit ? pal.amber : 0x5A648C);
  }
  if (live && s.liveOk && s.live.alt > 0) {  // the station itself
    Point p = place(s.live.alt, s.live.az);
    disc(p.x, p.y, 6, pal.bg);
    disc(p.x, p.y, 4.5f, s.live.lit ? 0xFFFFFF : pal.dim);
  } else if (lastLit > 1) {  // an arrow head where it goes dark
    Point tip = place(track[lastLit].alt, track[lastLit].az);
    Point from = place(track[lastLit - 2].alt, track[lastLit - 2].az);
    float way = atan2f(tip.y - from.y, tip.x - from.x);
    for (float side : {-.5f, .5f})
      line(tip.x, tip.y, tip.x - 9 * cosf(way + side), tip.y - 9 * sinf(way + side), 2.4f, pal.amber);
  }
}

static const Pass *passAt(const State &s, int i) { return i >= 0 && i < s.passCount ? &s.passes[i] : nullptr; }

static void cloudLine(const Font &f, int x, int y, Align a, int cloud) {
  if (cloud < 0)
    text(f, x, y, "No forecast yet", pal.dim, a);
  else if (cloud < 30)
    text(f, x, y, "Clear sky likely", pal.green, a);
  else if (cloud < 70)
    textf(f, x, y, pal.amber, a, "Some cloud, %d%%", cloud);
  else
    textf(f, x, y, pal.red, a, "Cloudy, %d%%", cloud);
}

// ---- the sky pages
static void nextFlyoverCard(const State &s) {
  card(8, 170, 224, 54);
  const Pass *p = passAt(s, s.nextGood);
  if (s.toast) {
    textFit(f15b, 20, 202, s.toast, pal.amber, 172, LEFT);
  } else if (p) {
    text(f13, 20, 190, "Next great ISS flyover", pal.dim);
    char b[80];
    Label at = timeText(p->start, s.h24);
    double left = p->start - s.now;
    if (left < DAY && left > 0)
      snprintf(b, sizeof b, "%s, in %s", at.s, countdown(left).s);
    else
      snprintf(b, sizeof b, "%s, %s", dayName(p->start, s.now).s, at.s);
    if (textWidth(f15b, b) > 172) {
      struct tm m = localTime(p->start);
      snprintf(b, sizeof b, "%s %s %d, %s", DAYS[m.tm_wday], MONTHS[m.tm_mon], m.tm_mday, at.s);
    }
    text(f15b, 20, 212, b, pal.amber);
  } else {
    text(f13, 20, 190, "ISS flyovers", pal.dim);
    text(f15b, 20, 212,
         !s.orbitOk       ? waitText(s, s.orbitMisses, "Getting the orbit...", "ISS service is down")
         : s.searched > 0 ? "None in the next 10 days"
                          : "Working them out...",
         pal.ink);
  }
}

static void drawClock(const State &s) {
  struct tm m = localTime(s.now);
  text(f15, 12, 24, dateText(m).s, pal.dim);
  int x = 226;
  if (s.battery >= 0) x = batteryIcon(x, s.battery, s.charging);
  bellIcon(x - 10, 18, quietNow(s.quiet, s.now), pal.dim, pal.bg);
  x -= 28;
  if (!s.wifiOk)
    text(f13, x, 24, "offline", pal.red, RIGHT);
  else if (s.alarm.on)
    alarmIcon(x - 8, 18, pal.dim);

  Label time = digits(m.tm_hour, m.tm_min, s.h24);
  int width = textWidth(f74, time.s), suffix = s.h24 ? -5 : textWidth(f18b, "PM");
  int left = (W - width - suffix - 5) / 2;
  text(f74, left, 92, time.s, pal.ink);
  if (!s.h24) text(f18b, left + width + 5, 92, m.tm_hour < 12 ? "AM" : "PM", pal.dim);

  if (const Weather &w = s.weather; w.ok) {
    weatherIcon(38, 134, 50, w.code, w.day);
    int end = textf(f36, 72, 146, pal.ink, LEFT, "%.0f" DEG, w.temp);
    end = end < 138 ? 138 : end + 4;
    char b[32];
    snprintf(b, sizeof b, "H %.0f" DEG "  L %.0f" DEG, w.hi, w.lo);
    text(end + textWidth(f15b, b) > 236 ? f13 : f15b, end, 130, b, pal.ink);
    text(f13, end, 148, weatherName(w.code), pal.dim);
  } else {
    waitForWeather(s, 122);
  }
  nextFlyoverCard(s);
  if (s.timeOk) moonDisc(210, 197, 14, moonElong(s.now), s.site.lat < 0);
}

static void drawNextPass(const State &s) {
  header(s, "Great ISS flyover");
  const Pass *p = passAt(s, s.nextGood);
  if (!p) {
    if (!s.orbitOk) return waitForOrbit(s);
    if (s.searched <= 0) return void(text(f15b, MID, 105, "Working out the passes...", pal.ink, CENTER));
    text(f15b, MID, 95, "None meet your limits", pal.ink, CENTER);
    text(f13, MID, 115, "in the next 10 days.", pal.dim, CENTER);
    text(f13, MID, 140, "To see more, ease the limits", pal.dim, CENTER);
    text(f13, MID, 157, "in Settings.", pal.dim, CENTER);
    return;
  }
  dome(s, s.track, s.trackCount, 62, 96, 54, s.alertPass == s.nextGood);
  double left = p->start - s.now;
  bool now = left <= 0 && s.now < p->end;
  text(f13, 126, 54, now ? "Overhead now" : "Starts in", pal.dim);
  text(f24b, 126, 79, countdown(now ? p->end - s.now : left).s, pal.amber);
  textf(f15b, 126, 103, pal.ink, LEFT, "Alt. %.0f" DEG, p->altPeak);
  textf(f13, 126, 121, pal.ink, LEFT, "Magnitude %.1f", p->mag);
  if (s.now - s.orbitEpoch > ORBIT_WARN) {
    text(f13, 126, 139, "Orbit data is old", pal.red);
  } else {
    long seconds = lround(p->end - p->start);
    textf(f13, 126, 139, pal.ink, LEFT, "%ld min %02ld sec", seconds / 60, seconds % 60);
  }
  card(8, 158, 224, 66);
  textf(f15b, 20, 178, pal.ink, LEFT, "%s, %s", dayName(p->start, s.now).s, timeText(p->start, s.h24).s);
  bellIcon(216, 176, !passOn(s.alerts, *p), pal.dim, pal.card);
  textf(f13, 20, 196, pal.dim, LEFT, "Look %s, then %s", compass(p->azStart), compass(p->azEnd));
  cloudLine(f13, 20, 214, LEFT, cloudAt(s.weather, p->peak));
}

static void passRow(const State &s, const Pass &p, int top) {
  int y = top + 19;
  Color c = p.good ? pal.amber : p.day ? pal.dim : pal.ink;
  if (p.good) card(5, top, 230, 27, 8);
  struct tm m = localTime(p.start);
  Label at = timeText(p.start, s.h24);
  if (char *space = strchr(at.s, ' ')) memmove(space, space + 1, strlen(space));
  textf(f13, 9, y, c, LEFT, "%s %d", DAYS[m.tm_wday], m.tm_mday);
  text(f13, 61, y, at.s, c);
  textf(f13, 146, y, c, RIGHT, "%.0f" DEG, p.altPeak);
  textf(f13, 177, y, c, RIGHT, "%.1f", p.mag);
  text(f13, 213, y, minSec(p.end - p.start).s, c, RIGHT);
  if (passOn(s.alerts, p))
    bellIcon(226, top + 13, false, pal.green, pal.card);
  else if (p.day)
    daylightIcon(226, top + 13);
  else
    disc(226, top + 13, 2.5f, pal.faint);
}

static void drawPasses(const State &s) {
  header(s, "ISS flyovers");
  if (!s.passCount) {
    if (!s.orbitOk) return waitForOrbit(s);
    text(f15b, MID, 115, s.searched > 0 ? "None in the next 10 days" : "Working them out...", pal.ink, CENTER);
    return;
  }
  double age = s.now - s.orbitEpoch;
  if (age > ORBIT_WARN)
    textf(f13, 12, 46, pal.red, LEFT, "Orbit %.0f days old", age / DAY);
  else
    text(f13, 12, 46, "Bell = alert", pal.dim);
  text(f13, 146, 46, "Alt.", pal.dim, RIGHT);
  text(f13, 177, 46, "Mag", pal.dim, RIGHT);
  text(f13, 213, 46, "Time", pal.dim, RIGHT);
  int row = 0;
  for (int i = 0; i < s.passCount && row < ROWS_SHOWN; i++)
    if (s.passes[i].end >= s.now) passRow(s, s.passes[i], 52 + row++ * 29);
}

static void drawWeather(const State &s) {
  header(s, "Weather");
  const Weather &w = s.weather;
  if (!w.ok) return waitForWeather(s, 105);
  weatherIcon(48, 76, 70, w.code, w.day);
  char temp[16], hi[16], lo[16];
  snprintf(temp, sizeof temp, "%.0f" DEG, w.temp);
  snprintf(hi, sizeof hi, "High %.0f" DEG, w.hi);
  snprintf(lo, sizeof lo, "Low %.0f" DEG, w.lo);
  // as big as it can be while the high and low still fit beside it
  int need = std::max(textWidth(f15, hi), textWidth(f15, lo));
  bool big = 102 + textWidth(f50, temp) + need <= 236;
  int x = big ? text(f50, 94, 84, temp, pal.ink) + 8 : text(f36, 94, 80, temp, pal.ink) + 6;
  if (x < 158 && 158 + need <= 236) x = 158;
  const Font &f = x + need <= 236 ? f15 : f13;
  text(f, x, 64, hi, pal.ink);
  text(f, x, 84, lo, pal.ink);
  textf(f15, MID, 128, pal.ink, CENTER, "%s, feels like %.0f" DEG, weatherName(w.code), w.feels);
  textf(f13, MID, 148, pal.dim, CENTER, "Wind %.0f %s  " DOT "  Humidity %d%%", w.wind, s.metric ? "km/h" : "mph",
        w.humidity);
  card(8, 158, 224, 66);
  int next = 0;
  while (next < w.hourCount && w.hours[next].t <= s.now) next++;
  for (int k = 0; k < 5 && next + k * 3 + 1 < w.hourCount; k++) {  // every third hour
    const Hour &h = w.hours[next + k * 3 + 1];
    int cx = 31 + k * 44, hour = localTime(h.t).tm_hour;
    if (s.h24)
      textf(f13, cx, 174, pal.dim, CENTER, "%02d:00", hour);
    else
      textf(f13, cx, 174, pal.dim, CENTER, "%d%s", (hour + 11) % 12 + 1, hour < 12 ? "am" : "pm");
    weatherIcon(cx, 191, 26, h.code, h.day);
    textf(f13, cx, 220, pal.ink, CENTER, "%.0f" DEG, h.temp);
  }
}

static void drawMoon(const State &s) {
  const double elongation = moonElong(s.now);
  const bool southern = s.site.lat < 0;
  header(s, phaseName(elongation));
  moonDisc(66, 92, 52, elongation, southern, onlyRed ? SOFT : 1);
  textf(f36, 132, 74, pal.ink, LEFT, "%.0f%%", moonIllum(s.now) * 100);
  text(f13, 132, 92, "lit", pal.dim);
  if (s.sky.moonrise <= 0 && s.sky.moonset <= 0) {
    text(f13, 132, 118, moonAlt(s.now, s.site) > -.833 ? "Up all day" : "Not up today", pal.ink);
  } else {
    textf(f13, 132, 118, pal.ink, LEFT, "Rises %s", timeText(s.sky.moonrise, s.h24).s);
    textf(f13, 132, 136, pal.ink, LEFT, "Sets %s", timeText(s.sky.moonset, s.h24).s);
  }
  card(8, 158, 224, 66);
  if (!s.sky.ok) return;
  static const char *const NAMES[] = {"New", "First qtr", "Full", "Last qtr"};
  int order[4] = {0, 1, 2, 3};
  std::sort(order, order + 4, [&](int a, int b) { return s.sky.phases[a] < s.sky.phases[b]; });
  for (int i = 0; i < 4; i++) {
    int q = order[i], x = 36 + i * 56;
    struct tm m = localTime(s.sky.phases[q]);
    moonDisc(x, 176, 11, q * 90 + .01, southern);
    text(f13, x, 203, NAMES[q], pal.dim, CENTER);
    textf(f13, x, 219, pal.ink, CENTER, "%s %d", MONTHS[m.tm_mon], m.tm_mday);
  }
}

// The average cloud cover while it is dark, or -1
static int cloudTonight(const State &s) {
  int hours = 0, sum = 0;
  for (double t = s.sky.dusk; t < s.sky.dawn; t += HOUR)
    if (int c = cloudAt(s.weather, t); c >= 0) sum += c, hours++;
  return hours ? sum / hours : -1;
}

static void tonightCard(const State &s) {
  const Sky &k = s.sky;
  const int cloud = cloudTonight(s);
  card(8, 36, 224, 64);
  if (k.night == N_NONE)
    text(f18b, 20, 58, "Too bright tonight", pal.dim);
  else if (cloud < 0)
    text(f18b, 20, 58, "No forecast yet", pal.dim);
  else if (cloud < 25)
    text(f18b, 20, 58, "Good night for it", pal.green);
  else if (cloud < 60)
    text(f18b, 20, 58, "Mixed clouds", pal.amber);
  else
    text(f18b, 20, 58, "Too cloudy", pal.red);

  Label dusk = timeText(k.dusk, s.h24), dawn = timeText(k.dawn, s.h24);
  switch (k.night) {
    case N_ALL: text(f13, 20, 76, "Dark all day and night", pal.ink); break;
    case N_NONE: text(f13, 20, 76, "The sky never gets dark", pal.ink); break;
    case N_UNTIL: textf(f13, 20, 76, pal.ink, LEFT, "Fully dark until %s", dawn.s); break;
    case N_FROM: textf(f13, 20, 76, pal.ink, LEFT, "Fully dark from %s", dusk.s); break;
    case N_TWILIGHT: textf(f13, 20, 76, pal.ink, LEFT, "Darkest %s " DASH " %s", dusk.s, dawn.s); break;
    default: textf(f13, 20, 76, pal.ink, LEFT, "Fully dark %s " DASH " %s", dusk.s, dawn.s);
  }
  if (cloud >= 0)
    textf(f13, 20, 93, pal.dim, LEFT, "Clouds %d%%, Moon %.0f%% lit", cloud, moonIllum((k.dusk + k.dawn) / 2) * 100);
  else
    textf(f13, 20, 93, pal.dim, LEFT, "Moon %.0f%% lit", moonIllum(k.dusk > 0 ? k.dusk : s.now) * 100);
}

static void targetRow(const State &s, const Target &t, int y) {
  static const char *const KIND[KINDS] = {"nebula", "galaxy", "cluster", "globular", "planetary", "stars"};
  const Dso &d = *t.d;
  const char *letter = strchr(DSO_KINDS, d.kind), *kind = KIND[letter ? letter - DSO_KINDS : 0];
  text(f15b, 12, y, d.name, pal.ink);
  text(f13, 228, y, timeText(t.t, s.h24).s, pal.amber, RIGHT);
  char what[48], where[16];
  if (d.mag < NO_MAG)
    snprintf(what, sizeof what, "%s, %s, %.1f", d.id, kind, d.mag);
  else
    snprintf(what, sizeof what, "%s, %s", d.id, kind);
  snprintf(where, sizeof where, "%.0f" DEG " %s", t.alt, compass(t.az));
  if (12 + textWidth(f13, what) > 224 - textWidth(f13, where))  // too long: leave out the commas
    *std::remove(what, what + strlen(what), ',') = 0;
  text(f13, 228, y + 14, where, pal.dim, RIGHT);
  text(f13, 12, y + 14, what, pal.dim);
}

static void drawTargets(const State &s) {
  header(s, "Scope tonight");
  if (!s.sky.ok) return void(text(f15, MID, 120, "One moment...", pal.dim, CENTER));
  tonightCard(s);
  if (!s.sky.targetCount)
    text(f13, MID, 150,
         s.sky.night == N_NONE ? "No targets until the nights get darker" : "Nothing fits your settings tonight",
         pal.dim, CENTER);
  Pager p(s.sky.targetCount, s.listPage);
  for (int i = p.first(); i < p.last(); i++) targetRow(s, s.sky.targets[i], 115 + (i - p.first()) * 30);
  p.draw(222, 58);
}

static void eventRow(const State &s, const SkyEv &e, int top) {
  struct tm m = localTime(e.t);
  bool eclipse = e.kind == EV_ECLIPSE;
  card(8, top, 224, 44, 11);
  text(f13, 31, top + 18, MONTHS[m.tm_mon], pal.dim, CENTER);
  textf(f18b, 31, top + 37, eclipse ? pal.red : pal.amber, CENTER, "%d", m.tm_mday);
  if (eclipse && e.t - s.now > 300 * DAY)  // so far off that the year matters more than the kind
    textf(f15b, 55, top + 19, pal.ink, LEFT, "%s eclipse, %d", strstr(e.title, "lunar") ? "Lunar" : "Solar",
          m.tm_year + 1900);
  else
    text(f15b, 55, top + 19, e.title, pal.ink);
  char b[60];
  if (e.kind == EV_METEORS)
    snprintf(b, sizeof b, "%s, %.0f%% Moon", e.detail, moonIllum(e.t + 4 * HOUR) * 100);
  else if (s.h24)
    to24(e.detail, b, sizeof b);
  else
    strcpy(b, e.detail);
  textFit(f13, 55, top + 36, b, pal.dim, 177, LEFT);
}

static void drawEvents(const State &s) {
  header(s, "Coming up");
  if (!s.eventsOk || !s.sky.ok) return void(text(f15b, MID, 115, "Working it out...", pal.ink, CENTER));
  static SkyEv list[MAXEV + 2];
  SkyEv *end = std::copy_if(s.events, s.events + s.eventCount, list, [&](const SkyEv &e) { return e.until >= s.now; });
  auto add = [&](const SkyEv &e) {
    SkyEv *at = std::upper_bound(list, end, e.t, [](double t, const SkyEv &x) { return t < x.t; });
    std::copy_backward(at, end, end + 1);
    *at = e;
    end++;
  };
  add({s.sky.phases[0], 0, EV_MOON, "New Moon", "Darkest skies of the month"});
  add({s.sky.phases[2], 0, EV_MOON, "Full Moon", "Bright all night"});
  Pager p(end - list, s.listPage);
  for (int i = p.first(); i < p.last(); i++) eventRow(s, list[i], 36 + (i - p.first()) * 48);
  p.draw(150, 24);
}

static void drawPlanets(const State &s) {
  header(s, "Planets tonight");
  if (!s.sky.ok) return void(text(f15, MID, 120, "One moment...", pal.dim, CENTER));
  text(f13, 12, 47, "Best time and altitude", pal.dim);
  for (int i = 0; i < PLANETS; i++) {
    const PlanetRow &p = s.sky.planets[i];
    const int y = 69 + i * 24;
    if (p.alt < 8) {
      text(f15, 12, y, PLANET_NAMES[i], pal.faint);
      text(f13, 228, y, p.alt > 0 ? "Too low" : "Not up", pal.faint, RIGHT);
      continue;
    }
    text(f15b, 12, y, PLANET_NAMES[i], pal.ink);
    text(f13, 152, y, timeText(p.t, s.h24).s, pal.amber, RIGHT);
    textf(f13, 228, y, p.alt >= s.scope.minAlt ? pal.ink : pal.dim, RIGHT, "%.0f" DEG " %s", p.alt, compass(p.az));
  }
}

// When a launch is due, as exactly as anyone knows it. Days, weeks and months are published in UTC
static void launchDay(char *out, size_t cap, const Launch &l, bool brief, bool h24) {
  const time_t t = l.time;
  struct tm m;
  l.precision <= L_AFTERNOON ? localtime_r(&t, &m) : gmtime_r(&t, &m);
  const char *day = DAYS[m.tm_wday], *month = MONTHS[m.tm_mon];
  const Label at = timeText(l.time - 30, h24);
  switch (l.precision) {
    case L_SECOND:
    case L_MINUTE:
    case L_HOUR:
      if (brief)
        snprintf(out, cap, "%s %d, %s", month, m.tm_mday, at.s);
      else
        snprintf(out, cap, "%s, %s %d, %s%s", day, month, m.tm_mday, l.precision == L_HOUR ? "about " : "", at.s);
      break;
    case L_MORNING:
    case L_AFTERNOON: {
      bool am = l.precision == L_MORNING;
      if (brief)
        snprintf(out, cap, "%s %d, %s", month, m.tm_mday, am ? "AM" : "PM");
      else
        snprintf(out, cap, "%s, %s %d, %s", day, month, m.tm_mday, am ? "morning" : "afternoon");
      break;
    }
    case L_DAY:
      if (brief)
        snprintf(out, cap, "%s %d", month, m.tm_mday);
      else
        snprintf(out, cap, "%s, %s %d", day, month, m.tm_mday);
      break;
    case L_WEEK: snprintf(out, cap, "%s %s %d", brief ? "Week," : "Week of", month, m.tm_mday); break;
    case L_MONTH: snprintf(out, cap, "%s %d", month, m.tm_year + 1900); break;
    default: snprintf(out, cap, "No date yet");
  }
}

static void launchCountdown(const Launch &l, double now) {
  const int y = 104;
  const double left = l.time - now;
  if (l.status == L_FLY) return void(text(f24b, MID, y, "In flight!", pal.amber, CENTER));
  if (l.status == L_HOLD) return void(text(f24b, MID, y, "On hold", pal.ink, CENTER));
  if (l.precision > L_HOUR)
    return void(text(f18b, MID, y, l.precision <= L_DAY ? "Time not set yet" : "Date not set yet", pal.ink, CENTER));
  if (left <= 0) return void(text(f24b, MID, y, "Liftoff time!", pal.amber, CENTER));
  const long k = (long)ceil(left), hours = (k + 1800) / 3600;
  if (l.precision == L_HOUR) {
    if (hours >= 48)
      textf(f24b, MID, y, pal.amber, CENTER, "About %ld days", (hours + 12) / 24);
    else if (hours > 1)
      textf(f24b, MID, y, pal.amber, CENTER, "About %ld hours", hours);
    else
      text(f24b, MID, y, "About an hour", pal.amber, CENTER);
  } else if (k >= 86400) {
    textf(f24b, MID, y, pal.amber, CENTER, "%ld day%s %ld:%02ld:%02ld", k / 86400, k >= 2 * 86400 ? "s" : "",
          k / 3600 % 24, k / 60 % 60, k % 60);
  } else {
    textf(f24b, MID, y, pal.amber, CENTER, "%ld:%02ld:%02ld", k / 3600, k / 60 % 60, k % 60);
  }
}

static void drawLaunches(const State &s) {
  header(s, "Next launches");
  const Launch *list[4];
  const int n = s.timeOk ? launchList(s.launches, s.now, s.spacex, list, 4) : 0;
  if (!n) {
    if (s.launches.ok && s.timeOk) return void(text(f15, MID, 112, "Nothing listed right now", pal.dim, CENTER));
    return waitBox(s, 105, s.launchMisses, "Getting the list...", "Launch list is down");
  }
  const Launch &next = *list[0];
  char b[80];
  float km, az;
  card(8, 36, 224, 120);
  textFit(f15b, MID, 56, next.name, pal.ink, 208, CENTER);
  snprintf(b, sizeof b, "%s%s%s", next.rocket, next.rocket[0] && next.provider[0] ? ", " : "", next.provider);
  textFit(f13, MID, 73, b, pal.dim, 208, CENTER);
  launchCountdown(next, s.now);
  launchDay(b, sizeof b, next, false, s.h24);
  text(f15, MID, 126, b, pal.ink, CENTER);
  const double age = s.now - s.launches.at;
  if (age > LIST_WARN) {
    textf(f13, MID, 146, pal.red, CENTER, "Last checked %.0f hours ago", age / HOUR);
  } else if (launchNear(next, s.site.lat, s.site.lon, km, az)) {
    int cloud = next.precision <= L_HOUR ? cloudAt(s.weather, next.time) : -1;
    if (cloud >= 0)
      snprintf(b, sizeof b, "Maybe visible %s, %d%% cloud", compass(az), cloud);
    else
      snprintf(b, sizeof b, "Maybe visible %s, %.0f %s", compass(az), s.metric ? km : km * .621371f,
               s.metric ? "km" : "mi");
    textFit(f13, MID, 146, b, pal.green, 216, CENTER);
  } else {
    textFit(f13, MID, 146, next.place, pal.dim, 208, CENTER);
  }
  for (int i = 1; i < n; i++) {
    const int y = 177 + (i - 1) * 23;
    const bool near = launchNear(*list[i], s.site.lat, s.site.lon, km, az);
    launchDay(b, sizeof b, *list[i], true, s.h24);
    text(f13, 228, y, b, pal.amber, RIGHT);
    textFit(f13, 12, y, list[i]->name, near ? pal.green : pal.ink, 206 - textWidth(f13, b), LEFT);
  }
}

static void drawScore(const State &s) {
  const Score &c = s.score;
  if (!c.ok) {
    header(s, "Scoreboard");
    return waitBox(s, 105, s.scoreMisses, "Getting the score...", "Scoreboard is down");
  }
  char b[24];
  snprintf(b, sizeof b, "%d launches", c.year);
  header(s, b);
  card(8, 36, 224, 54);
  snprintf(b, sizeof b, "%d", c.total);
  text(f36, 20, 77, b, pal.amber);
  const int x = 20 + textWidth(f36, b) + 14;
  textf(f15b, x, 59, pal.green, LEFT, "%d succeeded", c.won);
  textf(f13, x, 78, pal.dim, LEFT, "%d did not", c.total - c.won);
  const int most = std::max(1, c.rows[0].n);
  for (int i = 0; i < c.rowCount; i++) {
    const int y = 108 + i * 20;
    textFit(f13, 12, y, c.rows[i].name, pal.ink, 92, LEFT);
    roundRect(110, y - 10, std::max(4, 84 * c.rows[i].n / most), 11, 3, pal.cyan);
    textf(f13, 228, y, pal.ink, RIGHT, "%d", c.rows[i].n);
  }
  card(8, 176, 224, 50);
  text(f15b, 20, 196, "Starlink", pal.ink);
  if (int n = c.starlinkInOrbit; n >= 1000)
    textf(f15b, 220, 196, pal.amber, RIGHT, "%d,%03d in orbit", n / 1000, n % 1000);
  else if (n > 0)
    textf(f15b, 220, 196, pal.amber, RIGHT, "%d in orbit", n);
  if (s.now - c.at > SCORE_WARN)
    textf(f13, 20, 215, pal.red, LEFT, "Last checked %.0f days ago", (s.now - c.at) / DAY);
  else if (c.starlinkLaunches >= 0)
    textf(f13, 20, 215, pal.dim, LEFT, "%d launches this year", c.starlinkLaunches);
}

// ---- the last three pages
static void drawQuiet(const State &s) {  // one big button, so it can be hit in the dark
  header(s, "Quiet time");
  const bool napping = s.now < s.quiet.until, quiet = quietNow(s.quiet, s.now);
  const Color c = quiet ? pal.dim : pal.amber;
  card(8, 38, 224, 150, 14);
  disc(MID, 76, 16, c);
  roundRect(104, 76, 33, 21, 3, c);
  line(98, 98, 142, 98, 6, c);
  disc(MID, 106, 6, c);
  disc(MID, 58, 4.5f, c);
  if (quiet) {
    line(96, 110, 146, 56, 13, pal.card);
    line(96, 110, 146, 56, 6, pal.red);
  }
  if (s.quiet.off)
    text(f18b, MID, 140, "Sounds are off", pal.ink, CENTER);
  else if (quiet)
    textf(f18b, MID, 140, pal.ink, CENTER, "Silent until %s",
          (napping ? timeText(s.quiet.until - 30, s.h24) : hourText(s.quiet.to, s.h24)).s);
  else
    text(f18b, MID, 140, "Sounds are on", pal.ink, CENTER);
  text(f13, MID, 162,
       s.quiet.off ? "Turned off in Settings"
       : napping   ? "Tap for flyover sounds again"
       : quiet     ? "Quiet hours, set in Settings"
                   : "Tap to silence flyovers",
       pal.dim, CENTER);
  if (!quiet) text(f13, MID, 178, "for 8 hours", pal.dim, CENTER);
  text(f13, MID, 206, "A ringing alarm:", pal.ink, CENTER);
  text(f13, MID, 221, "touch the screen to stop it", pal.dim, CENTER);
}

static void qrCode(const char *ip, int top) {  // the address of the settings page, for a phone's camera
  constexpr int CELL = 5, LEFT_EDGE = 57, MARGIN = 16;
  static uint8_t cells[QR_N][QR_N];
  char url[40];
  snprintf(url, sizeof url, "http://%s/", ip);
  if (!qrMake(url, cells)) return;
  roundRect(LEFT_EDGE - MARGIN, top, QR_N * CELL + 2 * MARGIN, QR_N * CELL + 2 * MARGIN, 8, onlyRed ? 0x999999 : 0xFFFFFF);
  for (int y = 0; y < QR_N; y++)
    for (int x = 0; x < QR_N; x++)
      if (cells[y][x]) block(LEFT_EDGE + x * CELL, top + MARGIN + y * CELL, CELL, CELL, 0x000000);
}

static void drawSettings(const State &s) {  // the way to everything else
  if (s.wifiOk) {
    qrCode(s.ip, 3);
    text(f15b, MID, 178, "Settings and user manual", pal.ink, CENTER);
    text(f13, MID, 195, "Open it from the same Wi-Fi", pal.amber, CENTER);
    text(f18b, MID, 219, s.ip, pal.cyan, CENTER);
    return;
  }
  header(s, "Settings");
  card(8, 38, 224, 72);
  text(f18b, MID, 68, "No Wi-Fi", pal.red, CENTER);
  text(f13, MID, 92, "Settings need it. Still trying...", pal.dim, CENTER);
  card(8, 116, 224, 106);
  text(f15b, MID, 140, "New router or password?", pal.ink, CENTER);
  text(f13, MID, 164, "Hold the BOOT button for", pal.dim, CENTER);
  text(f13, MID, 181, "5 seconds. It is on the left when", pal.dim, CENTER);
  text(f13, MID, 198, "the USB port is at the bottom.", pal.dim, CENTER);
}

static void drawAbout(const State &s) {
  header(s, "About");
  card(8, 38, 224, 74);
  text(f15, 20, 60, "Night Sky Clock", pal.ink);
  if (s.freeKb) textf(f13, 222, 60, pal.dim, RIGHT, "%d KB free", s.freeKb);
  text(f36, 20, 99, VERSION + 1, pal.amber);
  int x = 20 + textWidth(f36, VERSION + 1) + 10;
  text(f13, x, 84, "version", pal.dim);
  text(f13, x, 100, "built " BUILT, pal.dim);

  int y = 130;
  auto row = [&](const char *name, Color c, const char *value) {
    text(f15, 12, y, name, pal.dim);
    textFit(f15b, 228, y, value, c, 154, RIGHT);
    y += 18;
  };
  char b[48];
  row("Location", pal.ink, s.label);
  row("Settings", s.wifiOk ? pal.cyan : pal.red, s.wifiOk ? s.ip : "Wi-Fi offline");

  if (s.alarm.on) {
    snprintf(b, sizeof b, "%s, %s", timeOfDay(s.alarm.hour, s.alarm.minute, s.h24).s, REPEAT_NAMES[s.alarm.repeat]);
    row("Alarm", pal.ink, b);
  } else {
    row("Alarm", pal.dim, "Off");
  }

  const double age = std::max(0., s.now - s.orbitEpoch);
  snprintf(b, sizeof b, age < 2 * DAY ? "%.0f hours old" : "%.0f days old", age / (age < 2 * DAY ? HOUR : DAY));
  row("ISS orbit", s.orbitOk && age > ORBIT_WARN ? pal.red : pal.ink, s.orbitOk ? b : "Waiting");

  snprintf(b, sizeof b, "%d%%, %s", s.battery, s.charging ? "charging" : "not charging");
  if (s.battery < 0)
    row("Battery", pal.ink, "None found");
  else
    row("Battery", s.charging ? pal.green : s.battery <= 20 ? pal.red : pal.ink, b);

  snprintf(b, sizeof b, "%ld min", s.uptime / 60);
  row("Running for", pal.ink, s.uptime >= 3600 ? countdown(s.uptime).s : b);
}

// ---- screens that take over
static void frame(int width) {  // a flashing border
  roundRect(0, 0, W, W, 18, pal.amber);
  roundRect(width, width, W - 2 * width, W - 2 * width, width == 5 ? 14 : 15, pal.bg);
}

static void drawAlarm(const State &s) {
  if ((long)s.now & 1) frame(5);
  char message[40];
  const int m = s.alarm.message;
  snprintf(message, sizeof message, "%s", m < ALARM_MSGS ? ALARM_TEXTS[m] : s.ownMsg[0] ? s.ownMsg : ALARM_TEXTS[0]);
  if (textWidth(f24b, message) <= 214) {
    text(f24b, MID, 62, message, pal.amber, CENTER);
  } else {  // too long for one line: break it at the space nearest the middle
    const int middle = strlen(message) / 2;
    char *best = nullptr;
    for (char *c = strchr(message + 1, ' '); c; c = strchr(c + 1, ' '))
      if (!best || abs(c - message - middle) < abs(best - message - middle)) best = c;
    if (best) {
      *best = 0;
      textFit(f24b, MID, 48, message, pal.amber, 214, CENTER);
      textFit(f24b, MID, 78, best + 1, pal.amber, 214, CENTER);
    } else {
      textFit(f18b, MID, 62, message, pal.amber, 214, CENTER);
    }
  }
  struct tm now = localTime(s.now);
  text(f74, MID, 152, digits(now.tm_hour, now.tm_min, s.h24).s, pal.ink, CENTER);
  text(f18b, MID, 190, "Touch to stop", pal.ink, CENTER);
  long left = std::max(0L, (long)(s.ringEnd - s.now));
  textf(f13, MID, 213, pal.dim, CENTER, "Stops by itself in %ld:%02ld", left / 60, left % 60);
}

static void drawAlert(const State &s) {
  const Pass *p = passAt(s, s.alertPass);
  if (!p) return;
  const double left = p->start - s.now;
  const bool now = left <= 0;
  if (!((long)s.now & 1)) frame(4);
  text(f24b, MID, 34, now ? "ISS is up now!" : "ISS flyover soon", pal.amber, CENTER);
  dome(s, s.alertTrack, s.alertTrackCount, 66, 108, 56, true);
  if (now && s.liveOk) {
    text(f13, 132, 72, "Look", pal.dim);
    text(f24b, 132, 98, compass(s.live.az), pal.ink);
    textf(f24b, 132, 126, pal.ink, LEFT, "%.0f" DEG " up", fmaxf(0, s.live.alt));
    textf(f15, 132, 150, pal.dim, LEFT, "%s left", countdown(p->end - s.now).s);
  } else {
    text(f13, 132, 72, "Starts in", pal.dim);
    text(f24b, 132, 98, countdown(left).s, pal.ink);
    text(f13, 132, 122, "First look", pal.dim);
    text(f24b, 132, 146, compass(p->azStart), pal.ink);
  }
  if (p->day)
    text(f15b, MID, 190, "Daylight, very hard to see", pal.dim, CENTER);
  else
    cloudLine(f15b, MID, 190, CENTER, cloudAt(s.weather, p->peak));
  textf(f13, MID, 210, pal.dim, CENTER, "Max. alt. %.0f" DEG ", magnitude %.1f", p->altPeak, p->mag);
  text(f13, MID, 227, "Tap to close", pal.faint, CENTER);
}

static void drawHello(const State &s) {  // after setup: the way to Settings and the manual
  text(f18b, MID, 19, "You're all set!", pal.amber, CENTER);
  qrCode(s.ip, 26);
  text(f13, MID, 198, "Settings and user manual", pal.ink, CENTER);
  text(f13, MID, 214, "Open it from the same Wi-Fi", pal.amber, CENTER);
  text(f18b, MID, 234, s.ip, pal.cyan, CENTER);
}

static void drawStarting(const State &s) {  // until the clock knows where and when it is
  if (!s.located && s.placeMissing) {
    char b[48];
    snprintf(b, sizeof b, "\"%.40s\"", s.place);
    text(f18b, MID, 60, "Location not found", pal.red, CENTER);
    textFit(f15, MID, 88, b, pal.ink, 220, CENTER);
    text(f13, MID, 122, "On a phone or computer", pal.dim, CENTER);
    text(f13, MID, 139, "on the same Wi-Fi, open", pal.dim, CENTER);
    text(f18b, MID, 166, s.ip, pal.cyan, CENTER);
    text(f13, MID, 192, "Try a bigger town nearby", pal.dim, CENTER);
  } else {
    if (s.located) {
      text(f18b, MID, 110, "Setting the clock...", pal.ink, CENTER);
      text(f13, MID, 134, s.wifiOk ? "Asking the internet for the time" : "Connecting to Wi-Fi", pal.dim, CENTER);
    } else {
      text(f18b, MID, 110, s.wifiOk ? "Finding your location..." : "Connecting to Wi-Fi", pal.ink, CENTER);
    }
    if (!s.wifiOk) text(f13, MID, 196, "Hold BOOT 5 seconds to redo Wi-Fi", pal.dim, CENTER);
  }
  text(f13, MID, 222, "Night Sky Clock " VERSION, pal.dim, CENTER);
}

static void drawPage(const State &s) {
  static void (*const DRAW[P_COUNT])(const State &) = {drawClock,   drawNextPass, drawPasses,  drawWeather,  drawMoon,
                                                       drawTargets, drawEvents,   drawPlanets, drawLaunches, drawScore,
                                                       drawQuiet,   drawSettings, drawAbout};
  DRAW[s.page](s);
  dots(s);
}

static void start(bool red) {
  usePalette(red);
  onlyRed = red || themeIsRed();
  clear(pal.bg);
}

static void finish() {
  if (onlyRed) redden();
}

void uiDraw(const State &s) {
  uiTheme(s.theme);
  start(s.red);
  if (!s.located || !s.timeOk || !s.tzOk)
    drawStarting(s);
  else if (s.ringing)
    drawAlarm(s);
  else if (s.alert && s.alertPass >= 0)
    drawAlert(s);
  else if (s.hello)
    drawHello(s);
  else
    drawPage(s);
  finish();
}

void uiSetup(const Setup &s) {
  start(false);
  text(f18b, MID, 30, "Night Sky Clock setup", pal.amber, CENTER);
  text(f13, MID, 52, "On a phone or computer, join:", pal.dim, CENTER);
  card(8, 62, 224, 72);
  text(f13, 20, 82, "Network", pal.dim);
  text(f15b, 86, 82, s.network, pal.ink);
  text(f13, 20, 116, "Password", pal.dim);
  text(f24b, 86, 119, s.pass, pal.ink);
  text(f13, MID, 158, "Then open this in your browser:", pal.dim, CENTER);
  text(f24b, MID, 186, "192.168.4.1", pal.cyan, CENTER);
  text(f13, MID, 216, s.cancel ? "Tap the screen to cancel" : "Ignore any no-internet warning", pal.dim, CENTER);
  finish();
}

void uiMsg(const char *title, const char *detail, bool red) {
  start(red);
  text(f18b, MID, 106, title, pal.ink, CENTER);
  if (detail) text(f15, MID, 132, detail, pal.dim, CENTER);
  finish();
}
