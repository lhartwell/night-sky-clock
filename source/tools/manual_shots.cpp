// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
// Draws the example pictures for the manual, with made-up numbers. genmanual.py builds and runs this.
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"
#include "rules.h"
#include "ui.h"

static const double NOW = 1798157760;  // Dec 24, 2026, 6:16 PM in Chicago
static const char TLE1[] = "1 25544U 98067A   26357.96178094  .00000000  00000-0  93700-4 0  9990";
static const char TLE2[] = "2 25544  51.6320  80.8060 0006320  39.0471 320.9615 15.49970662    12";

static void fillSky(State &s) {
  Sky &k = s.sky;
  const double noon = NOW - 6 * HOUR - 16 * MINUTE;
  const Night n = nightOf(noon, s.site);
  k.dusk = n.dusk, k.dawn = n.dawn, k.night = n.kind;
  k.moonrise = crossing(moonAlt, s.site, NOW, NOW + 25 * HOUR, -.833, 1);
  k.moonset = crossing(moonAlt, s.site, NOW, NOW + 25 * HOUR, -.833, -1);
  for (int q = 0; q < 4; q++) k.phases[q] = nextPhase(NOW, q);
  k.targetCount = pickTargets(NOW, noon + 13 * HOUR, s.site, k.targets, TARGETS, 30, ALL_KINDS);
  planetsTonight(NOW, noon + DAY, s.site, k.planets);
  k.ok = true;
}

static void fillWeather(Weather &w) {
  static const uint8_t CODES[] = {3, 61, 66, 0, 95};
  w = {};
  w.ok = w.day = true;
  w.day = false;
  w.at = NOW;
  w.temp = 41, w.feels = 36, w.hi = 48, w.lo = 33, w.wind = 8, w.humidity = 71, w.code = 2;
  for (int i = 0; i < 120; i++) {
    const int later = i - 11;  // hours after 7 PM, which is the first one still to come
    w.hours[w.hourCount++] = {(uint32_t)(NOW - 16 * MINUTE - 10 * HOUR + i * HOUR), 39.3f - later / 3.f, 20,
                              CODES[later < 0 ? 0 : later / 3 % 5], later > 8 && later < 22};
  }
}

static void fillLaunches(State &s) {
  Launches &l = s.launches;
  l.list[0] = {NOW + 3 * HOUR + 12 * MINUTE + 34,
               L_SECOND,
               L_GO,
               0,
               0,
               false,
               "Weather satellite",
               "Sample rocket",
               "Sample Space",
               "Cape Canaveral, Florida"};
  l.list[1] = {NOW + 31 * HOUR, L_MINUTE, L_GO, 0, 0, false, "Moon lander", "", "", ""};
  l.list[2] = {NOW + 77 * HOUR, L_MINUTE, L_GO, 0, 0, false, "Station supplies", "", "", ""};
  l.list[3] = {NOW + 10 * DAY, L_DAY, L_TBD, 0, 0, false, "Space telescope", "", "", ""};
  l.count = 4;
  l.at = NOW;
  l.ok = true;
  s.score = {true, NOW, 2026, 200, 194, 3, {{"Company A", 100}, {"Country B", 60}, {"Company C", 20}}, 75, 9000};
}

static void save(int n) {
  char name[16];
  snprintf(name, sizeof name, "p%02d.ppm", n);
  FILE *f = fopen(name, "wb");
  fprintf(f, "P6 %d %d 255\n", W, W);
  for (int i = 0; i < W * W; i++) {
    const int r = fb[i] >> 11, g = fb[i] >> 5 & 63, b = fb[i] & 31;
    const uint8_t rgb[] = {(uint8_t)(r * 255 / 31), (uint8_t)(g * 255 / 63), (uint8_t)(b * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

int main() {
  static uint16_t picture[W * W];
  static State s;
  fb = picture;
  setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
  tzset();
  s.now = NOW;
  s.timeOk = s.tzOk = s.wifiOk = s.located = s.eventsOk = true;
  s.site = {41.8781, -87.6298, .12};
  strcpy(s.label, "Chicago, Illinois");
  strcpy(s.ip, "192.168.86.74");
  s.pageMask = ALL_SKY;
  s.battery = 80;
  s.freeKb = 182;
  s.uptime = 3 * 86400 + 4 * 3600;
  s.limits = {40, -1.5f, 0};
  s.alerts.lead = 10;
  s.alerts.autoGood = true;
  s.alarm = {true, 17, 0, R_WEEKDAYS, 1, 2, 1};
  s.scope = {30, 13, ALL_KINDS};
  s.orbitOk = issSetTle(TLE1, TLE2);
  s.orbitEpoch = NOW - 9 * HOUR;
  s.searched = NOW;
  s.passCount = issPasses(NOW, 10, s.site, s.limits, s.passes, MAXP, nullptr, 0);
  s.nextGood = s.alertPass = markGood(s.passes, s.passCount, s.limits, NOW);
  s.trackCount = issTrack(s.passes[s.nextGood], s.site, s.track, MAXTRACK);
  s.eventCount = computeEvents(NOW, s.site, s.events, MAXEV, nullptr);
  fillSky(s);
  fillWeather(s.weather);
  fillLaunches(s);

  for (s.page = 0; s.page < P_COUNT; s.page++) {
    uiDraw(s);
    save(s.page);
  }

  State ring = s;
  struct tm m;
  time_t t = NOW;
  localtime_r(&t, &m);
  ring.now = NOW - (m.tm_hour - 17) * HOUR - m.tm_min * MINUTE + 15;
  ring.ringEnd = ring.now + 105;
  ring.ringing = true;
  uiDraw(ring);
  save(P_COUNT);

  uiSetup({"NightSky-Setup", "48213907", false});
  save(P_COUNT + 1);

  State alert = s;
  alert.alert = true;
  for (int i = 0; i < s.passCount; i++)  // a good one that starts in the west
    if (s.passes[i].altPeak > 50) alert.alertPass = i;
  const Pass &p = s.passes[alert.alertPass];
  alert.alertTrackCount = issTrack(p, s.site, alert.alertTrack, MAXTRACK);
  alert.now = p.start - 8 * MINUTE - 32;
  if ((long)alert.now & 1) alert.now++;
  fillWeather(alert.weather);
  for (Hour &h : alert.weather.hours) h.t += 4 * 86400;
  uiDraw(alert);
  save(P_COUNT + 2);
}
