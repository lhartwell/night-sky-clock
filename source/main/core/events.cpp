// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "events.h"
#include <algorithm>
#include <iterator>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "eclipse_data.h"
#include "timetext.h"

constexpr double HOUR = 3600, DAY = 86400;
constexpr double SUN_EDGE = -.6;  // the Sun's edge is on the horizon

static double wrap180(double x) {
  x = fmod(x + 180, 360);
  return x < 0 ? x + 180 : x - 180;
}

static Label clockText(double t) {
  struct tm m = localTime(t + 30);
  return timeOfDay(m.tm_hour, m.tm_min, false);
}

static double evening(double t) {  // 8 PM on the evening of the night that holds t
  struct tm m = localTime(t);
  if (m.tm_hour < 12) m.tm_mday--;
  m.tm_hour = 20;
  m.tm_min = m.tm_sec = 0;
  m.tm_isdst = -1;
  return mktime(&m);
}

// ---- the list being made
namespace {
class Planner {
 public:
  Planner(double now, const Site &s, SkyEv *out, int cap, void (*rest)())
      : now(now), first(floor(now / DAY) * DAY - DAY), last(now + 366 * DAY), s(s), out(out), cap(cap), resting(rest) {}
  int run();

 private:
  const double now, first, last;
  const Site &s;
  SkyEv *const out;
  const int cap;
  int count = 0, room = 0;
  void (*const resting)();

  void rest() {
    if (resting) resting();
  }
  double altitude(double t, RaDec p) { return altaz(t, s, p).alt; }
  void add(const SkyEv &e);
  template <class... Args>
  void add(double t, double until, EventKind kind, const char *detail, const char *title, Args... args);
  void meteors();
  void seasons();
  void planets();
  void innerPlanet(int p, double best);
  void outerPlanet(int p, double best, double elongation);
  void pairs();
  RaDec body(int i, double t);
  template <class Work>
  void eclipses(int n, const Work &work, double (*time)(int));
};
}  // namespace

void Planner::add(const SkyEv &e) {  // in time order. When the list is full, the last one makes way
  if (e.until < now) return;
  if (count == room) {
    if (out[count - 1].t <= e.t) return;
    count--;
  }
  SkyEv *at = std::upper_bound(out, out + count, e.t, [](double t, const SkyEv &x) { return t < x.t; });
  std::copy_backward(at, out + count, out + count + 1);
  *at = e;
  count++;
}

template <class... Args>
void Planner::add(double t, double until, EventKind kind, const char *detail, const char *title, Args... args) {
  SkyEv e = {t, until, kind, "", ""};
  snprintf(e.title, sizeof e.title, title, args...);
  snprintf(e.detail, sizeof e.detail, "%s", detail);
  add(e);
}

// ---- meteor showers
static const struct Shower {
  const char *name;
  float lon, rate, ra, dec;  // the Sun's longitude at the peak (J2000), rate under perfect skies, where they come from
} SHOWERS[] = {
    {"Quadrantid", 283.15, 80, 230, 49.5}, {"Lyrid", 32.32, 18, 271, 34},    {"Eta Aquariid", 45.5, 50, 338, -1},
    {"Delta Aquariid", 127, 25, 340, -16}, {"Perseid", 140, 100, 48, 58},    {"Orionid", 208, 20, 95, 16},
    {"Leonid", 235.27, 15, 152, 22},       {"Geminid", 262.2, 120, 112, 33}, {"Ursid", 270.7, 10, 217, 76}};

void Planner::meteors() {
  double lon = sunAt(first).lon;
  for (double t = first; t < last; t += DAY) {
    rest();
    const double nextLon = sunAt(t + DAY).lon, step = wrap180(nextLon - lon);
    const double drift = .01397 * ((t - 946728000) / (365.25 * DAY));  // the zero point has moved since 2000
    for (const Shower &m : SHOWERS) {
      const double ahead = wrap180(m.lon + drift - lon);
      if (ahead <= 0 || ahead > step) continue;
      const double night = evening(t + DAY * ahead / step);
      double highest = 0;
      for (double x = night - 4 * HOUR; x < night + 13 * HOUR; x += 1200)
        if (sunAlt(x, s) <= -12) highest = std::max(highest, altitude(x, {m.ra * D2R, m.dec * D2R}));
      const double rate = m.rate * sin(highest * D2R);
      if (highest < 10 || rate < 4) continue;
      char detail[32];
      snprintf(detail, sizeof detail, "Up to %d/hour", rate >= 20 ? (int)lround(rate / 5) * 5 : (int)lround(rate));
      add(night, night + 10 * HOUR, EV_METEORS, detail, "%s meteors", m.name);
    }
    lon = nextLon;
  }
}

// ---- seasons
void Planner::seasons() {
  static const char *const SEASON[] = {"Spring equinox", "Summer solstice", "Fall equinox", "Winter solstice"};
  static const char *const MONTH[] = {"March equinox", "June solstice", "September equinox", "December solstice"};
  double lon = sunAt(first).lon;
  for (double t = first; t < last; t += DAY) {
    const double nextLon = sunAt(t + DAY).lon;
    for (int q = 0; q < 4; q++) {
      const double ahead = wrap180(q * 90 - lon);
      if (ahead <= 0 || ahead > wrap180(nextLon - lon)) continue;
      double lo = t, hi = t + DAY;
      for (int i = 0; i < 24; i++) {
        const double mid = (lo + hi) / 2;
        (wrap180(sunAt(mid).lon - q * 90) < 0 ? lo : hi) = mid;
      }
      const int here = s.lat < 0 ? (q + 2) & 3 : q;  // seasons are the other way round in the south
      add(lo, lo + 12 * HOUR, EV_SEASON,
          !(q & 1)    ? "Day and night nearly equal"
          : here == 1 ? "Longest day of the year"
                      : "Longest night of the year",
          fabs(s.lat) < 12 ? MONTH[q] : SEASON[here]);  // and there are none to speak of near the equator
    }
    lon = nextLon;
  }
}

// ---- planets at their best: farthest from the Sun in the sky
void Planner::planets() {
  for (int p = 0; p < PLANETS; p++) {
    double before = 0, elongation = 0;
    for (double t = first - 2 * DAY; t < last; t += DAY) {
      rest();
      const double after = separation(planetAt(p, t), sunAt(t));
      if (before > 0 && elongation >= before && elongation > after) {
        if (p > 1)
          outerPlanet(p, t - DAY, elongation);
        else if (elongation > 15)
          innerPlanet(p, t - DAY);
      }
      before = elongation;
      elongation = after;
    }
  }
}

void Planner::outerPlanet(int p, double best, double elongation) {
  const double dec = planetAt(p, best).dec * R2D, sunDec = sunAt(best).dec * R2D, night = evening(best);
  const double midnightSun = fabs(s.lat + sunDec) - 90;  // near the poles the Sun may not get low enough
  if (elongation <= 165 || 90 - fabs(s.lat - dec) <= 10 || midnightSun >= (p < 5 ? -6 : -12)) return;
  add(night, night + 10 * HOUR, EV_PLANET,
      p < 5    ? "Up all night at its brightest"
      : p == 5 ? "All night. Use binoculars"
               : "All night. Use a telescope",
      "%s at its best", PLANET_NAMES[p]);
}

void Planner::innerPlanet(int p, double best) {  // Mercury and Venus show only at twilight
  const RaDec there = planetAt(p, best);
  const double tilt = 23.4393 * D2R, night = evening(best);
  const double lon = atan2(sin(there.ra) * cos(tilt) + tan(there.dec) * sin(tilt), cos(there.ra)) * R2D;
  const bool east = wrap180(lon - sunAt(best).lon) > 0;  // east of the Sun = in the evening
  double prev = sunAlt(night - 8 * HOUR, s);
  for (double t = night - 8 * HOUR; t < night + 16 * HOUR; t += 300) {
    const double alt = sunAlt(t + 300, s);
    if (east ? prev > -6 && alt <= -6 : prev < -6 && alt >= -6) {
      if (altitude(t, planetAt(p, t)) >= (p ? 12 : 8))
        add(night, night + 13 * HOUR, EV_PLANET, east ? "Look west after sunset" : "Look east before sunrise",
            "%s easy to spot", PLANET_NAMES[p]);
      return;
    }
    prev = alt;
  }
}

// ---- close pairs, only while both stand clear of the horizon in a dark enough sky
RaDec Planner::body(int i, double t) {  // 0 the Moon, then Venus, Mars, Jupiter and Saturn
  if (i) return planetAt(i, t);
  const Moon m = moonAt(t);
  const double shift = asin(6378.14 / m.distKm);  // it is close enough to look shifted from here
  const double g = siderealTime(t) + s.lon * D2R, u = s.lat * D2R;
  const double x = cos(m.dec) * cos(m.ra) - sin(shift) * cos(u) * cos(g);
  const double y = cos(m.dec) * sin(m.ra) - sin(shift) * cos(u) * sin(g);
  const double z = sin(m.dec) - sin(shift) * sin(u);
  return {atan2(y, x), atan2(z, hypot(x, y))};
}

void Planner::pairs() {
  constexpr int BODIES = 5;
  struct Best {
    double apart = 99, t = 0;
  } closest[BODIES][BODIES];
  auto finish = [&](int i, int j) {  // they have moved apart again: keep the closest they came
    Best &b = closest[i][j];
    if (b.apart < (i ? 1.6 : 3.0)) {
      char detail[44];
      const Label at = hourText(localTime(b.t + 1800).tm_hour, false);
      if (b.apart < .35)
        snprintf(detail, sizeof detail, "Almost touching, %s", at.s);
      else
        snprintf(detail, sizeof detail, "%.1f\x7f apart around %s", b.apart, at.s);
      add(b.t, b.t + 2 * HOUR, EV_PAIR, detail, "%s near %s", i ? PLANET_NAMES[i] : "Moon", PLANET_NAMES[j]);
    }
    b = Best();
  };
  for (double noon = evening(now) - 8 * HOUR - DAY; noon < last; noon += DAY) {
    rest();
    RaDec midnight[BODIES];
    for (int i = 0; i < BODIES; i++) midnight[i] = body(i, noon + 12 * HOUR);
    for (int i = 0; i < BODIES; i++)
      for (int j = i + 1; j < BODIES; j++) {
        Best &b = closest[i][j];
        if (b.t && noon - b.t > 8 * DAY) finish(i, j);
        if (separation(midnight[i], midnight[j]) > (i ? 4 : 11)) continue;
        for (double t = noon; t < noon + DAY; t += 1200) {
          if (sunAlt(t, s) > -6) continue;
          const RaDec second = body(j, t);
          if (altitude(t, second) < 8) continue;
          const RaDec first = body(i, t);
          if (altitude(t, first) < 8) continue;
          const double apart = separation(first, second);
          if (apart < b.apart) b = {apart, t};
        }
        rest();
      }
  }
  for (int i = 0; i < BODIES; i++)
    for (int j = i + 1; j < BODIES; j++)
      if (closest[i][j].t && closest[i][j].t < last - 8 * DAY) finish(i, j);
}

// ---- solar eclipses, from Besselian elements: the Moon's shadow on a plane through Earth's center
struct Shadow {
  double off, outer, inner;  // our distance from its middle, and the size of its two parts where we are
  double magnitude() const { return (outer - off) / (outer + inner); }
  bool central() const { return off < fabs(inner); }
};

template <int N>
static double curve(const float (&c)[N], double h) {
  double v = c[N - 1];
  for (int i = N - 2; i >= 0; i--) v = c[i] + h * v;
  return v;
}

static Shadow shadowAt(const SolE &e, double t, const Site &s) {
  constexpr double FLAT = .99664719;  // Earth is a little flat
  const double h = (t - e.t) / 3600, d = curve(e.d, h), H = curve(e.mu, h) + s.lon * D2R;
  const double u = atan(FLAT * tan(s.lat * D2R)), rs = FLAT * sin(u), rc = cos(u);
  const double x = rc * sin(H), y = rs * cos(d) - rc * cos(H) * sin(d), z = rs * sin(d) + rc * cos(H) * cos(d);
  return {hypot(curve(e.x, h) - x, curve(e.y, h) - y), curve(e.l1, h) - z * e.tf1, curve(e.l2, h) - z * e.tf2};
}

// The share of the Sun's face that is covered, 0..1, with the Sun's radius as 1
static double coverOf(const Shadow &w) {
  const double r = (w.outer - w.inner) / (w.outer + w.inner), c = 2 * w.off / (w.outer + w.inner);  // size and offset
  if (c >= 1 + r) return 0;
  if (c <= fabs(1 - r)) return r >= 1 ? 1 : r * r;
  const double p = acos((c * c + 1 - r * r) / (2 * c)), q = acos((c * c + r * r - 1) / (2 * c * r));
  return (p + r * r * q - .5 * sqrt((1 + r - c) * (c + 1 - r) * (c - 1 + r) * (c + 1 + r))) / M_PI;
}

static bool solarEclipse(int i, const Site &s, SkyEv &out) {  // false if it cannot be seen from here
  const SolE &e = SOLAR[i];
  auto sunUp = [&](double t) { return sunAlt(t, s) > SUN_EDGE; };
  auto magnitude = [&](double t) { return shadowAt(e, t, s).magnitude(); };
  double best = 0, peak = 0, end = 0;
  for (double t = e.t - 3.5 * HOUR; t <= e.t + 3.5 * HOUR; t += 120) {
    const double m = magnitude(t);
    if (m <= 0 || !sunUp(t)) continue;
    end = t;
    if (m > best) best = m, peak = t;
  }
  if (!peak) return false;
  for (double step = 60; step >= 1; step /= 2)  // to the second
    for (double move : {-step, step})
      while (magnitude(peak + move) > best && sunUp(peak + move)) best = magnitude(peak += move);
  if ((float)best < .01) return false;

  const Shadow w = shadowAt(e, peak, s);
  const Label at = clockText(peak);
  const char *title = !w.central()  ? "Partial solar eclipse"
                      : w.inner < 0 ? "Total solar eclipse"
                                    : "Ring of fire eclipse";
  out = {peak, end, EV_ECLIPSE, "", ""};
  strcpy(out.title, title);
  if (w.central()) {
    auto inside = [&](double t) { return shadowAt(e, t, s).central() && sunUp(t); };
    double from = peak, to = peak;
    while (peak - from < 900 && inside(from - 1)) from--;
    while (to - peak < 900 && inside(to + 1)) to++;
    const int seconds = lround(to - from + 1);
    snprintf(out.detail, sizeof out.detail, "%dm %02ds at %s. Filter!", seconds / 60, seconds % 60, at.s);
  } else {
    const int percent = std::min(99L, lround((float)coverOf(w) * 100));
    if (percent < 1)
      snprintf(out.detail, sizeof out.detail, "Barely, at %s. Filter!", at.s);
    else
      snprintf(out.detail, sizeof out.detail, "%d%% at %s. Filter!", percent, at.s);
  }
  return true;
}

// ---- lunar eclipses. How deep the Moon is between the start and the middle follows the shadow's straight path
static bool lunarEclipse(int i, const Site &s, SkyEv &out) {
  const LunE &e = LUNAR[i];
  double best = -1, peak = 0;
  for (int m = -(int)e.part; m <= (int)e.part; m++) {
    const double t = e.t + m * 60., a = abs(m), x = a / e.part;
    if (moonAlt(t, s) < 0) continue;
    const double depth = e.mag <= 1   ? e.mag * (1 - x * x)
                         : a <= e.tot ? 1 + (e.mag - 1) * (1 - a / e.tot)
                                      : (e.part - a) / (e.part - e.tot);
    if (depth > best) best = depth, peak = t;
  }
  if (best <= 0) return false;
  out = {peak, e.t + e.part * 60, EV_ECLIPSE, "", ""};
  const Label at = clockText(peak);
  if (best >= 1) {
    strcpy(out.title, "Total lunar eclipse");
    snprintf(out.detail, sizeof out.detail, "Turns red, best %s", at.s);
  } else {
    strcpy(out.title, "Partial lunar eclipse");
    snprintf(out.detail, sizeof out.detail, "%d%% shaded, best %s", (int)std::clamp(lround((float)best * 100), 1L, 99L),
             at.s);
  }
  return true;
}

// Always the next one of its kind, plus any others within the year
template <class Work>
void Planner::eclipses(int n, const Work &work, double (*time)(int)) {
  bool found = false;
  for (int i = 0; i < n; i++) {
    if (time(i) <= now - 15000 || (found && time(i) >= last)) continue;
    rest();
    SkyEv e;
    if (!work(i, s, e) || e.until < now) continue;
    if (count == room) count--;
    add(e);
    found = true;
  }
}

int Planner::run() {
  room = cap - 2;  // two places are kept for the eclipses
  meteors();
  seasons();
  planets();
  pairs();
  room = cap;
  eclipses(std::size(SOLAR), solarEclipse, [](int i) { return (double)SOLAR[i].t; });
  eclipses(std::size(LUNAR), lunarEclipse, [](int i) { return (double)LUNAR[i].t; });
  return count;
}

int computeEvents(double now, const Site &s, SkyEv *out, int cap, void (*rest)()) {
  return Planner(now, s, out, cap, rest).run();
}
