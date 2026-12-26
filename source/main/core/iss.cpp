// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
// The space station: where it is, when it flies over, and whether anyone could see it.
#include <math.h>
#include <string.h>
#include "SGP4.h"
#include "astro.h"

constexpr double ISS_BRIGHTNESS = -1.8;  // its magnitude from 1000 km away, half lit
constexpr double EARTH_KM = 6378.137, SHADOW_KM = 6375;
constexpr float RISEN = 10;  // degrees up before it counts as visible

static elsetrec orbit;
static bool haveOrbit = false;

static bool goodLine(const char *l, char number) {
  if (strlen(l) < 69 || l[0] != number || strncmp(l + 2, "25544", 5)) return false;
  int sum = 0;
  for (int i = 0; i < 68; i++) sum += l[i] >= '0' && l[i] <= '9' ? l[i] - '0' : l[i] == '-';
  return sum % 10 == l[68] - '0';
}

bool issSetTle(const char *l1, const char *l2) {
  if (!goodLine(l1, '1') || !goodLine(l2, '2')) return false;
  char a[130] = {}, b[130] = {};  // the reader writes into its input
  memcpy(a, l1, 69);
  memcpy(b, l2, 69);
  double unused1, unused2, unused3;
  elsetrec fresh = {};
  SGP4Funcs::twoline2rv(a, b, 'c', 'm', 'i', wgs72, unused1, unused2, unused3, fresh);
  if (fresh.error) return false;
  orbit = fresh;
  return haveOrbit = true;
}

double issEpoch() { return haveOrbit ? (orbit.jdsatepoch - 2440587.5 + orbit.jdsatepochF) * 86400 : 0; }

static double dot(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// The parts of the sums that depend only on where the clock is
struct Observer {
  double sinLat, cosLat, lon, across, up;  // across and up: km from Earth's axis and from the equator
  explicit Observer(const Site &s) : sinLat(sin(s.lat * D2R)), cosLat(cos(s.lat * D2R)), lon(s.lon * D2R) {
    constexpr double E2 = 0.00669437999;  // Earth is a little flat
    double n = EARTH_KM / sqrt(1 - E2 * sinLat * sinLat);
    across = (n + s.altKm) * cosLat;
    up = (n * (1 - E2) + s.altKm) * sinLat;
  }
};

static bool look(double t, const Observer &ob, IssNow &o) {
  double r[3], v[3];
  if (!haveOrbit || !SGP4Funcs::sgp4(orbit, (t - issEpoch()) / 60.0, r, v)) return false;
  const double turn = siderealTime(t) + ob.lon, st = sin(turn), ct = cos(turn);
  const double d[3] = {r[0] - ob.across * ct, r[1] - ob.across * st, r[2] - ob.up}, range = sqrt(dot(d, d));
  const double south = ob.sinLat * ct * d[0] + ob.sinLat * st * d[1] - ob.cosLat * d[2];
  const double east = -st * d[0] + ct * d[1];
  const double zenith = ob.cosLat * ct * d[0] + ob.cosLat * st * d[1] + ob.sinLat * d[2];
  o = {(float)(atan2(east, -south) * R2D), (float)(asin(zenith / range) * R2D), 99, false};
  if (o.az < 0) o.az = (float)(atan2(east, -south) * R2D + 360);
  if (o.alt < 0) return true;

  const Sun sun = sunAt(t);
  const double toSun[3] = {cos(sun.dec) * cos(sun.ra), cos(sun.dec) * sin(sun.ra), sin(sun.dec)};
  const double along = dot(r, toSun);
  o.lit = along > 0 || sqrt(dot(r, r) - along * along) > SHADOW_KM;
  const double c = -dot(d, toSun) / range, phase = acos(c < -1 ? -1 : c > 1 ? 1 : c);  // the angle Sun - station - us
  o.mag = ISS_BRIGHTNESS - 15.0 + 2.5 * log10(range * range / (sin(phase) + (M_PI - phase) * cos(phase)));
  return true;
}

bool issLook(double t, const Site &s, IssNow &o) { return look(t, Observer(s), o); }

bool passGood(const Pass &p, const Limits &l) {
  return !p.day && p.altPeak >= l.minAlt - .05f && p.mag <= l.maxMag + .05f && p.end - p.start >= l.minSec - 1;
}

int issPasses(double t0, double days, const Site &s, const Limits &l, Pass *out, int cap, void (*rest)(), int dayMax) {
  const Observer ob(s);
  const double end = t0 + days * 86400;
  int n = 0, daytime = 0, count = 0;
  auto breathe = [&] {
    if (rest && ++count % 20 == 0) rest();
  };
  IssNow o;
  for (double t = t0; t < end && n - daytime < cap - dayMax;) {
    breathe();
    if (!look(t, ob, o)) break;
    // take big steps while it is far below the horizon
    if (o.alt < RISEN - .1f) {
      t += o.alt < -25 ? 240 : o.alt < -12 ? 100 : 20;
      continue;
    }
    // it is up: walk back to where it rose, then forward
    double x = t;
    while (x > t0 - 900 && look(x - 2, ob, o) && o.alt >= RISEN) x -= 2;
    Pass p = {};
    p.altPeak = -1;
    p.day = sunAlt(x + 180, s) > -5;
    const bool skip = p.day && daytime >= dayMax;
    for (; look(x, ob, o) && (o.alt >= RISEN || x <= t); x += 2) {
      breathe();
      if (o.alt < RISEN) continue;
      if (!o.lit || skip) {
        if (p.start) break;  // it went into the shadow
        continue;
      }
      if (!p.start) {
        p.start = x;
        p.azStart = o.az;
      }
      if (o.alt > p.altPeak) {
        p.peak = x;
        p.altPeak = o.alt;
        p.azPeak = o.az;
        p.mag = o.mag;
      }
      p.end = x;
      p.azEnd = o.az;
    }
    while (look(x, ob, o) && o.alt >= RISEN - .1f) x += 20;  // the rest of it, in the dark
    if (p.start && p.end - p.start >= 20 && p.end > t0) {
      p.good = passGood(p, l);
      daytime += p.day;
      out[n++] = p;
    }
    t = x + 300;
  }
  return n;
}

int issTrack(const Pass &p, const Site &s, TrackPt *out, int cap) {
  const Observer ob(s);
  int n = 0;
  IssNow o;
  for (double t = p.start - 300; t <= p.end + 300 && n < cap; t += 10)
    if (look(t, ob, o) && o.alt >= 0) out[n++] = {o.az, o.alt, o.lit && o.alt >= RISEN - .5f};
  return n;
}
