// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
// Draws every page in many situations and works out the sky for many places, then prints a fingerprint of
// each. If the output is the same as in golden.txt, the clock looks and calculates exactly as it did. See
// README.md.
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "events.h"
#include "geo.h"
#include "qr.h"
#include "ui.h"
#include "draw.h"
#include "rules.h"
#include "theme.h"
#include "timetext.h"

static uint64_t fnv(const void *p, size_t n, uint64_t h = 14695981039346656037ull) {
  for (const uint8_t *b = (const uint8_t *)p; n--; b++) h = (h ^ *b) * 1099511628211ull;
  return h;
}

static void say(const char *what, int i, uint64_t h) { printf("%s %d %016llx\n", what, i, (unsigned long long)h); }

static void zone(const char *tz) {
  setenv("TZ", tz, 1);
  tzset();
}

static const double NOW = 1798157760;  // Dec 24, 2026, 6:16 PM in Chicago
static const char TLE1[] = "1 25544U 98067A   26357.96178094  .00000000  00000-0  93700-4 0  9990";
static const char TLE2[] = "2 25544  51.6320  80.8060 0006320  39.0471 320.9615 15.49970662    12";

struct Spot {
  Site site;
  const char *tz;
};

static const Spot SPOTS[] = {{{41.8781, -87.6298, .12}, "CST6CDT,M3.2.0,M11.1.0"},
                             {{43.3603, -5.8448, .12}, "CET-1CEST,M3.5.0,M10.5.0/3"},
                             {{21.31, -157.86, .12}, "HST10"},
                             {{-33.87, 151.21, .12}, "AEST-10AEDT,M10.1.0,M4.1.0/3"},
                             {{69.65, 18.96, .12}, "CET-1CEST,M3.5.0,M10.5.0/3"},
                             {{-77.85, 166.67, .12}, "NZST-12NZDT,M9.5.0,M4.1.0/3"},
                             {{0.35, 32.58, .12}, "EAT-3"},
                             {{51.48, 0, .12}, "GMT0BST,M3.5.0/1,M10.5.0"}};

static State base;

static void fillSky(State &s, double now) {
  Sky &k = s.sky;
  double noon = floor((now - 18 * 3600) / 86400) * 86400 + 18 * 3600;
  k.sunset = crossing(sunAlt, s.site, noon, noon + 86400, -.833, -1);
  k.sunrise = crossing(sunAlt, s.site, noon, noon + 86400, -.833, 1);
  Night n = nightOf(noon, s.site);
  k.dusk = n.dusk;
  k.dawn = n.dawn;
  k.night = n.kind;
  k.moonrise = crossing(moonAlt, s.site, now, now + 90000, -.833, 1);
  k.moonset = crossing(moonAlt, s.site, now, now + 90000, -.833, -1);
  for (int q = 0; q < 4; q++) k.phases[q] = nextPhase(now, q);
  k.targetCount =
      k.dusk > 0 ? pickTargets(fmax(k.dusk, now), fmax(k.dawn, now), s.site, k.targets, TARGETS, 30, 63) : 0;
  planetsTonight(noon, noon + 86400, s.site, k.planets);
  k.ok = true;
}

static void launchReply(char *o) {
  int n = sprintf(o, "{\"count\":9,\"results\":[");
  static const char *WHO[] = {"SpaceX", "United Launch Alliance", "Rocket Lab"};
  for (int i = 0; i < 7; i++)
    n += sprintf(
        o + n,
        "%s{\"name\":\"Falcon %d | Caf\\u00e9 sat %d\",\"net\":\"2026-12-%02dT%02d:30:00Z\",\"net_precision\":{\"id\":%d},"
        "\"status\":{\"id\":%d},\"launch_service_provider\":{\"name\":\"%s\",\"abbrev\":\"AB%d\"},\"rocket\":{\"id\":3,"
        "\"configuration\":{\"name\":\"Rocket %d\"}},\"mission\":%s,\"pad\":{\"latitude\":\"%.2f\",\"longitude\":%.2f,"
        "\"location\":{\"name\":\"Cape Canaveral, FL, USA\"}},\"list\":[1,2,{\"name\":\"no\"}]}",
        i ? "," : "", i, i, 25 + i % 6, i * 3, i,
        i == 2   ? 5
        : i == 4 ? 3
                 : 1,
        WHO[i % 3], i, i, i % 2 ? "null" : "{\"name\":\"A rather long mission name that will not fit on one line\"}",
        28.5, -80.6 - i);
  sprintf(o + n, "]}");
}

static void setUp() {
  State &s = base;
  s.site = SPOTS[0].site;
  zone(SPOTS[0].tz);
  s.now = NOW;
  s.timeOk = s.wifiOk = s.located = s.tzOk = true;
  s.pageMask = ALL_SKY;
  s.battery = 80;
  s.limits = {40, -1.5f, 0};
  s.alerts.lead = 5;
  s.alerts.autoGood = true;
  s.scope = {30, 13, ALL_KINDS};
  s.orbitOk = issSetTle(TLE1, TLE2);
  s.orbitEpoch = issEpoch();
  s.searched = NOW;
  s.passCount = issPasses(NOW - 600, 10, s.site, s.limits, s.passes, MAXPS, nullptr, DAYP);
  s.nextGood = markGood(s.passes, s.passCount, s.limits, NOW);
  s.alertPass = s.nextGood;
  s.trackCount = issTrack(s.passes[s.nextGood], s.site, s.track, 90);
  s.alertTrackCount = s.trackCount;
  memcpy(s.alertTrack, s.track, sizeof s.track);
  fillSky(s, NOW);
  s.eventCount = computeEvents(NOW, s.site, s.events, MAXEV, nullptr);
  s.eventsOk = true;
  Weather &w = s.weather;
  w.ok = true;
  w.temp = 41.2f, w.feels = 36, w.hi = 48.4f, w.lo = 33.1f, w.wind = 7.9f;
  w.humidity = 71, w.cloud = 38, w.code = 2;
  w.at = NOW;
  static const uint8_t CODES[] = {0, 1, 2, 3, 45, 51, 56, 61, 63, 65, 71, 75, 77, 80, 85, 95, 99};
  for (int i = 0; i < 180; i++)
    w.hours[w.hourCount++] = {(uint32_t)(1798092000 + i * 3600), 30 + i % 24 * .7f, (uint8_t)(i * 7 % 101),
                              CODES[i % 17], i % 24 > 7 && i % 24 < 17};
  static char reply[8000];
  launchReply(reply);
  LaunchReader r;
  r.feed(reply, strlen(reply));
  r.finish(s.launches, NOW);
  s.score.ok = true;
  s.score.at = NOW - 3600;
  s.score.year = 2026, s.score.total = 312, s.score.won = 301;
  s.score.rowCount = 3;
  strcpy(s.score.rows[0].name, "SpaceX"), s.score.rows[0].n = 160;
  strcpy(s.score.rows[1].name, "China Aerospace Corporation" + 8), s.score.rows[1].n = 81;
  strcpy(s.score.rows[2].name, "Rocket Lab"), s.score.rows[2].n = 1;
  s.score.starlinkLaunches = 111, s.score.starlinkInOrbit = 9876;
  s.alarm = {true, 17, 5, 1, 1, 2, 1};
  strcpy(s.label, "Chicago, Illinois");
  strcpy(s.place, "Chicago, IL");
  strcpy(s.ip, "192.168.86.74");
  s.uptime = 273600;
  s.freeKb = 182;
}

static int shots;

static bool versioned(const char *what, const State &s) { return s.page == P_ABOUT || !strcmp(what, "start"); }

static void shoot(const char *what, const State &s) {
  uiDraw(s);
  if (versioned(what, s)) {  // leave out the rows that show the version, which is meant to change
    if (!strcmp(what, "start"))
      memset(fb + W * 205, 0, W * 35 * 2);
    else if (!s.alert && !s.ringing)
      memset(fb + W * 65, 0, W * 45 * 2);
  }
  say(what, shots++, fnv(fb, W * W * 2));
}

static void allPages(const char *what, State s) {
  for (int p = 0; p < P_COUNT; p++) {
    s.page = p;
    shoot(what, s);
  }
}

static void screens() {
  allPages("plain", base);
  for (int t = 0; t < THEMES; t++) {
    State s = base;
    s.theme = t;
    allPages("theme", s);
  }
  State s = base;
  s.h24 = s.metric = true;
  s.charging = true;
  s.battery = 12;
  allPages("h24", s);
  s = base;
  s.red = true;
  s.wifiOk = false;
  s.battery = -1;
  allPages("offline", s);
  for (int miss = 0; miss < 4; miss += 3) {
    s = base;
    s.weather.ok = s.launches.ok = s.score.ok = s.orbitOk = s.eventsOk = s.sky.ok = false;
    s.passCount = 0, s.nextGood = s.alertPass = -1;
    s.weatherMisses = s.orbitMisses = s.launchMisses = s.scoreMisses = miss;
    allPages("missing", s);
    s.wifiOk = false;
    allPages("missing", s);
    s.orbitOk = true;
    allPages("missing", s);
    s.searched = 0;
    allPages("missing", s);
  }
  s = base;  // stale data and odd corners
  s.orbitEpoch -= 7 * 86400;
  s.launches.at -= 5 * 3600;
  s.score.at -= 3 * 86400;
  s.quiet.until = NOW + 5000;
  s.pageMask = 0x155;
  s.listPage = 3;
  s.battery = 100;
  s.toast = "Chime off until 2:16 AM or so";
  allPages("stale", s);
  s.quiet = {0, true, 17, 7, false};
  allPages("quiet", s);
  s.quiet.off = true;
  s.alarm.on = false;
  allPages("quiet", s);
  for (int k = 0; k < 8; k++) {  // time marching on
    s = base;
    s.now += k * 86400 * 1.37;
    s.listPage = k;
    s.weather.code = (int[]){0, 1, 3, 45, 66, 73, 95, 61}[k];
    s.weather.day = k & 1;
    s.weather.temp = k * 17 - 20;
    fillSky(s, s.now);
    allPages("later", s);
  }
  for (auto &p : SPOTS) {
    s = base;
    s.site = p.site;
    zone(p.tz);
    fillSky(s, NOW);
    allPages("place", s);
    s.now += 180 * 86400;
    fillSky(s, s.now);
    allPages("place", s);
  }
  zone(SPOTS[0].tz);
  const Pass &g = base.passes[base.nextGood];
  for (double t : {g.start - 300., g.start - 5., g.start + 1., g.peak, g.end - 3.}) {  // the alert, before and during
    for (int k = 0; k < 4; k++) {
      s = base;
      s.alert = true;
      s.now = t + k;
      s.theme = k;
      s.liveOk = t >= g.start && issLook(s.now, s.site, s.live);
      if (k == 3) s.passes[s.alertPass].day = true;
      shoot("alert", s);
      s.alert = false;
      s.page = P_ISS;
      shoot("alert", s);
    }
  }
  for (int m = 0; m <= ALARM_MSGS; m++)
    for (int k = 0; k < 2; k++) {
      s = base;
      s.ringing = true;
      s.ringEnd = NOW + 105;
      s.now += k;
      s.h24 = k;
      s.alarm.message = m;
      strcpy(s.ownMsg, k ? "Unbreakablelongsingleword!!" : "Feed the cat and the dog");
      shoot("ring", s);
    }
  s = base;
  s.hello = true;
  shoot("hello", s);
  s.located = false;
  shoot("start", s);
  s.placeMissing = 1;
  shoot("start", s);
  s.wifiOk = false;
  shoot("start", s);
  s.placeMissing = 0;
  shoot("start", s);
  s.located = true;
  s.timeOk = false;
  shoot("start", s);
  for (int k = 0; k < 2; k++) uiSetup({"NightSky-Setup", "48213907", k == 1}), say("setup", k, fnv(fb, W * W * 2));
  for (int k = 0; k < 2; k++) uiMsg("Saved!", "Restarting...", k), say("msg", k, fnv(fb, W * W * 2));
  for (int k = 0; k < 40; k++) {
    uiCustom(k * 7654321u & 0xFFFFFF, k * 1234567u & 0xFFFFFF);
    s = base;
    s.theme = T_CUSTOM;
    s.page = k % P_COUNT;
    shoot("custom", s);
  }
}

// In a red style, no screen may have any other light in it
static void onlyRed(const char *what) {
  int other = 0;
  for (int i = 0; i < W * W; i++) other += (fb[i] & 0x07FF) != 0;
  if (other) printf("%s: %d dots are not red\n", what, other);
}

static void nightVision() {
  for (int style : {T_RED, T_CUSTOM}) {
    uiCustom(0x000000, 0xFF3020);
    State s = base;
    s.theme = style;
    auto look = [&](const char *what) { shoot("night", s), onlyRed(what); };
    for (s.page = 0; s.page < P_COUNT; s.page++) look("page");
    s.wifiOk = false;
    for (s.page = 0; s.page < P_COUNT; s.page++) look("offline page");
    s.wifiOk = s.hello = true;
    look("hello");
    s.ringing = true;
    look("alarm");
    s.ringing = false, s.alert = true;
    look("alert");
    s.placeMissing = 1, s.located = false;
    look("start");
    uiSetup({"NightSky-Setup", "48213907", false}), onlyRed("setup");
    uiMsg("Saved!", "Restarting...", false), onlyRed("message");
  }
}

static void sky() {
  int i = 0;
  for (auto &p : SPOTS) {
    zone(p.tz);
    for (int d = 0; d < 6; d++, i++) {
      double t = NOW + d * 61 * 86400.;
      static SkyEv e[MAXEV];
      memset((void *)e, 0, sizeof e);
      int n = computeEvents(t, p.site, e, MAXEV, nullptr);
      uint64_t h = fnv(&n, sizeof n);
      for (int k = 0; k < n; k++)
        h = fnv(&e[k].t, 8, fnv(e[k].title, strlen(e[k].title), fnv(e[k].detail, strlen(e[k].detail), h)));
      say("events", i, h);
      for (int m : {10, 30, 60})
        for (int kinds : {63, 1, 18}) {
          static Target g[TARGETS];
          Night nt = nightOf(floor(t / 86400) * 86400 + 43200 - p.site.lon * 240, p.site);
          int c = pickTargets(nt.dusk, nt.dawn, p.site, g, TARGETS, m, kinds);
          h = fnv(&nt.dusk, 8, fnv(&nt.dawn, 8, fnv(&nt.kind, 4, fnv(&c, 4))));
          for (int k = 0; k < c; k++)
            h = fnv(&g[k].t, 8, fnv(&g[k].alt, 4, fnv(&g[k].az, 4, fnv(g[k].d->id, strlen(g[k].d->id), h))));
          say("targets", i * 9 + m + kinds, h);
        }
      static PlanetRow r[7];
      planetsTonight(t, t + 86400, p.site, r);
      h = 1;
      for (auto &q : r) h = fnv(&q.t, 8, fnv(&q.alt, 4, fnv(&q.az, 4, h)));
      say("planets", i, h);
    }
    for (int day = 0; day < 2; day++)
      for (float alt : {10.f, 40.f}) {
        static Pass ps[MAXPS];
        int n = issPasses(NOW, 10, p.site, {alt, -1.5f, 60}, ps, day ? MAXPS : MAXP, nullptr, day ? DAYP : 0);
        uint64_t h = fnv(&n, 4);
        for (int k = 0; k < n; k++) {
          const Pass &x = ps[k];
          h = fnv(&x.start, 8, fnv(&x.peak, 8, fnv(&x.end, 8, h)));
          h = fnv(&x.azStart, 4, fnv(&x.azPeak, 4, fnv(&x.azEnd, 4, fnv(&x.altPeak, 4, fnv(&x.mag, 4, h)))));
          h = fnv(&x.good, 1, fnv(&x.day, 1, h));
        }
        printf("passes %d ", n);
        say("", i, h);
      }
    double v[4] = {crossing(moonAlt, p.site, NOW, NOW + 90000, 0, 1), nextPhase(NOW, 1), moonIllum(NOW),
                   moonElong(NOW)};
    say("moon", i, fnv(v, sizeof v));
  }
  zone(SPOTS[0].tz);
}

static void words() {
  static const char *Q[] = {
      "Chicago, IL",      "Chicago IL", "10001", "Oviedo, Spain", " Saint-Jean , X ", "x", "S\xc3\xa3o Paulo, Brazil",
      "New York, NY, USA"};
  for (auto q : Q)
    for (int pass = 0; pass < 2; pass++) {
      PlaceQuery p;
      bool ok = geoQuery(q, pass, p);
      printf("geo %d [%s] %s\n", ok, ok ? p.filter : "", ok ? p.url : "");
    }
  for (auto c : {"41.9, -87.6", "41.9 -87.6", "91,0", "1,2,3", "abc", "5", "-12.5;130.8 "}) {
    double a = 0, b = 0;
    bool ok = parseCoords(c, a, b);
    printf("coords %d %.3f %.3f\n", ok, a, b);
  }
  static const char J[] =
      "{\"results\":[{\"name\":\"Chicago Heights\",\"latitude\":41.5,\"longitude\":-87.6,\"country_code\":\"US\",\"country\":\"United States\",\"admin1\":\"Indiana\",\"timezone\":\"America/Chicago\"},{\"name\":\"Chicago\",\"latitude\":41.85,\"longitude\":-87.65,\"country_code\":\"US\",\"country\":\"United States\",\"admin1\":\"Illinois\",\"timezone\":\"America/Chicago\"},{\"name\":\"Oxford\",\"latitude\":51.7,\"longitude\":-1.2,\"country_code\":\"GB\",\"country\":\"United Kingdom\",\"admin1\":\"England\",\"timezone\":\"Europe/London\"}]}";
  for (auto f : {"", "IL", "Illinois, USA", "UK", "France", "England", "IL, UK"}) {
    Place p = {};
    bool ok = geoPick(J, f, p);
    printf("pick %d [%s] [%s] %.2f %.2f\n", ok, p.label, p.tz, p.lat, p.lon);
  }
  char o[64];
  for (auto t :
       {"Up to 75/hour at 10 PM", "Turns red, best 12:05 AM", "9:05 AM", "3m 02s at 1:30 PM. Filter!", "12 AM"})
    to24(t, o, sizeof o), printf("to24 %s\n", o);
  for (int c = 0; c < 100; c++) printf("%s;", weatherName(c));
  puts("");
  for (int h = 0; h < 24; h++)
    for (int k = 0; k < 4; k++) {
      Quiet q = {0, true, (uint8_t)(h * 5 % 24), (uint8_t)h, k == 3};
      char b[48];
      quietText(q, NOW + k * 9000, false, b);
      printf("%d %s;", quietNow(q, NOW + k * 9000), b);
    }
  puts("");
  Picks k = {};
  for (int i = 0; i < 20; i++)
    pickSet(k, NOW + i * 5000, i & 1, NOW + i * 300), printf("%d%d ", k.count, pickGet(k, NOW + i * 4000));
  puts("");
  for (int i = 0; i < 400; i++) printf("%d", tiltDir(sinf(i * .7f), cosf(i * .3f), sinf(i * .11f)) + 1);
  puts("");
  for (int i = 0; i < 40; i++) printf("%d ", tiltLearn(0xE4, i & 3, i >> 2 & 3, i & 16));
  puts("");
  for (int p = -1; p < P_COUNT; p++)
    printf("%d%d%d%d%d ", pageOn(0x155, p), chimeHit(p, 200, 40), listHit(p, 99), touchSwipe(p, 100, 45),
           p < 0 ? 0 : pageStep(p, -1, 0x155));
  puts("");
  static char reply[8000];
  launchReply(reply);
  for (int cut : {0, 1, 300, 2000})
    for (int sx = 0; sx < 2; sx++) {
      LaunchReader r(sx);
      r.feed(reply, strlen(reply) - cut);
      Launches l = {};
      printf("launches %d %d", r.finish(l, NOW), l.count);
      const Launch *x[MAXL];
      int n = launchList(l, NOW, sx, x, MAXL);
      for (int i = 0; i < n; i++) {
        float km, az;
        bool near_ = launchNear(*x[i], 27, -81, km, az);
        printf(" [%s|%s|%s|%s|%.0f|%d|%d|%.2f %.2f|%d %.1f %.1f]", x[i]->name, x[i]->rocket, x[i]->provider,
               x[i]->place, x[i]->time, x[i]->precision, x[i]->status, x[i]->lat, x[i]->lon, near_, km, az);
      }
      puts("");
    }
  static const char OL[] =
      "{\"generated_at\":\"2026-12-24T20:00:00Z\",\"launches\":[{\"mission\":\"Starlink\",\"net\":\"2026-12-26T01:00:00Z\",\"net_precision\":\"minute\",\"status_abbrev\":\"Go\",\"vehicle\":{\"name\":\"Falcon 9\"},\"provider\":{\"name\":\"SpaceX\",\"abbrev\":\"SpX\"},\"pad\":{\"location\":\"Vandenberg SFB\"}}]}";
  LaunchReader r;
  r.feed(OL, sizeof OL - 1);
  Launches l = {};
  printf("ol %d %s %s %s %s %d %.0f\n", r.finish(l, NOW), l.list[0].name, l.list[0].rocket, l.list[0].provider,
         l.list[0].place, l.list[0].precision, l.at);
  Score sc = {};
  static const char SJ[] =
      "{\"year\":2026,\"total\":312,\"generated_at\":\"2026-12-24T20:00:00Z\",\"outcomes\":{\"success\":301},\"by_provider\":[{\"name\":\"SpaceX\",\"key\":\"spx\",\"count\":160},{\"name\":\"China Aerospace Science and Technology Corporation\",\"key\":\"casc\",\"count\":81}],\"starlink\":{\"launches_ytd\":111,\"active_in_orbit\":9876}}";
  printf("score %d %d %d %d %s %s %d %d %.0f\n", parseScore(SJ, NOW, sc), sc.year, sc.total, sc.rowCount,
         sc.rows[0].name, sc.rows[1].name, sc.starlinkLaunches, sc.starlinkInOrbit, sc.at);
  for (auto u : {"http://192.168.86.74/", "http://10.0.0.5/", "https://this-address-is-far-too-long.example/"}) {
    static uint8_t m[QR_N][QR_N];
    memset(m, 0, sizeof m);
    printf("qr %d %016llx\n", qrMake(u, m), (unsigned long long)fnv(m, sizeof m));
  }
}

int main() {
  static uint16_t frame[W * W];
  fb = frame;
  setUp();
  words();
  sky();
  screens();
  nightVision();
}
