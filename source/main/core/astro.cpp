// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "astro.h"
#include <algorithm>
#include <initializer_list>
#include <math.h>
#include <string.h>
#include "dso_data.h"

const char *const PLANET_NAMES[PLANETS] = {"Mercury", "Venus", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune"};

const char *compass(float az) {
  static const char *const NAMES[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                      "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
  return NAMES[(int)(az / 22.5f + 0.5f) % 16];
}

// ---- time and coordinates
static double norm360(double x) {
  x = fmod(x, 360.0);
  return x < 0 ? x + 360 : x;
}

static double daysSince2000(double t) { return t / 86400.0 + 2440587.5 - 2451545.0; }

// Centuries since 2000, on the steady clock that the planets keep. It runs about 70 seconds ahead of ours
static double centuries(double t) { return (t / 86400.0 + 2440587.5 + 70.0 / 86400 - 2451545.0) / 36525.0; }

double siderealTime(double t) {
  double d = daysSince2000(t), T = d / 36525;
  return norm360(280.46061837 + 360.98564736629 * d + 0.000387933 * T * T) * D2R;
}

AltAz altaz(double t, const Site &s, RaDec p) {
  double H = siderealTime(t) + s.lon * D2R - p.ra, lat = s.lat * D2R;
  double sl = sin(lat), cl = cos(lat), sd = sin(p.dec), cd = cos(p.dec), ch = cos(H);
  return {asin(sl * sd + cl * cd * ch) * R2D, norm360(atan2(-cd * sin(H), sd * cl - cd * ch * sl) * R2D)};
}

double separation(RaDec a, RaDec b) {
  double x = sin((a.dec - b.dec) / 2), y = sin((a.ra - b.ra) / 2), h = x * x + cos(a.dec) * cos(b.dec) * y * y;
  return 2 * asin(sqrt(h > 1 ? 1 : h)) * R2D;
}

// ---- Sun and Moon, from Jean Meeus, "Astronomical Algorithms"
// The slow wobble of Earth's axis moves everything a little (nutation)
static double moonNode(double T) { return (125.04 - 1934.136 * T) * D2R; }
static double axisTilt(double T) { return (23.439291 - 0.0130042 * T + 0.00256 * cos(moonNode(T))) * D2R; }

Sun sunAt(double t) {
  double T = centuries(t), L = 280.46646 + 36000.76983 * T, M = (357.52911 + 35999.05029 * T) * D2R;
  double C = (1.914602 - 0.004817 * T) * sin(M) + 0.019993 * sin(2 * M) + 0.000289 * sin(3 * M);
  double lon = norm360(L + C - 0.00569 - 0.00478 * sin(moonNode(T)));
  double e = axisTilt(T), l = lon * D2R;
  return {{atan2(cos(e) * sin(l), cos(l)), asin(sin(e) * sin(l))}, lon};
}

// Chapter 47, the largest terms: multiples of D, M, M' and F, then longitude (millionths of a degree) and distance (m)
static const struct {
  int8_t d, m, p, f;
  int32_t lon, dist;
} MOON_LON[] = {{0, 0, 1, 0, 6288774, -20905355}, {2, 0, -1, 0, 1274027, -3699111}, {2, 0, 0, 0, 658314, -2955968},
                {0, 0, 2, 0, 213618, -569925},    {0, 1, 0, 0, -185116, 48888},     {0, 0, 0, 2, -114332, -3149},
                {2, 0, -2, 0, 58793, 246158},     {2, -1, -1, 0, 57066, -152138},   {2, 0, 1, 0, 53322, -170733},
                {2, -1, 0, 0, 45758, -204586},    {0, 1, -1, 0, -40923, -129620},   {1, 0, 0, 0, -34720, 108743},
                {0, 1, 1, 0, -30383, 104755},     {2, 0, 0, -2, 15327, 10321},      {0, 0, 1, 2, -12528, 0},
                {0, 0, 1, -2, 10980, 79661},      {4, 0, -1, 0, 10675, -34782},     {0, 0, 3, 0, 10034, -23210},
                {4, 0, -2, 0, 8548, -21636},      {2, 1, -1, 0, -7888, 24208},      {2, 1, 0, 0, -6766, 30824},
                {1, 0, -1, 0, -5163, -8379},      {1, 1, 0, 0, 4987, -16675},       {2, -1, 1, 0, 4036, -12831},
                {2, 0, 2, 0, 3994, -10445},       {4, 0, 0, 0, 3861, -11650},       {2, 0, -3, 0, 3665, 14403},
                {0, 1, -2, 0, -2689, -7003},      {2, -1, -2, 0, 2390, 10056},      {1, 0, 1, 0, -2348, 6322},
                {2, -2, 0, 0, 2236, -9884}};

static const struct {
  int8_t d, m, p, f;
  int32_t lat;
} MOON_LAT[] = {{0, 0, 0, 1, 5128122}, {0, 0, 1, 1, 280602},  {0, 0, 1, -1, 277693}, {2, 0, 0, -1, 173237},
                {2, 0, -1, 1, 55413},  {2, 0, -1, -1, 46271}, {2, 0, 0, 1, 32573},   {0, 0, 2, 1, 17198},
                {2, 0, 1, -1, 9266},   {0, 0, 2, -1, 8822},   {2, -1, 0, -1, 8216},  {2, 0, -2, -1, 4324},
                {2, 0, 1, 1, 4200},    {2, 1, 0, -1, -3359},  {2, -1, -1, 1, 2463},  {2, -1, 0, 1, 2211},
                {2, -1, -1, -1, 2065}, {0, 1, -1, -1, -1870}, {4, 0, -1, -1, 1828}};

Moon moonAt(double t) {
  double T = centuries(t);
  double Lp = 218.3164477 + 481267.88123421 * T - 0.0015786 * T * T;
  double D = 297.8501921 + 445267.1114034 * T - 0.0018819 * T * T;
  double M = 357.5291092 + 35999.0502909 * T - 0.0001536 * T * T;
  double Mp = 134.9633964 + 477198.8675055 * T + 0.0087414 * T * T;
  double F = 93.2720950 + 483202.0175233 * T - 0.0036539 * T * T;
  double E = 1 - 0.002516 * T - 0.0000074 * T * T, sumLon = 0, sumDist = 0, sumLat = 0;
  for (auto &k : MOON_LON) {
    double a = (k.d * D + k.m * M + k.p * Mp + k.f * F) * D2R, e = k.m == 0 ? 1 : k.m * k.m == 1 ? E : E * E;
    sumLon += k.lon * e * sin(a);
    sumDist += k.dist * e * cos(a);
  }
  for (auto &k : MOON_LAT) {
    double a = (k.d * D + k.m * M + k.p * Mp + k.f * F) * D2R;
    sumLat += k.lat * (k.m == 0 ? 1 : E) * sin(a);
  }
  // the pull of Venus and Jupiter, and Earth not being a ball
  double A1 = (119.75 + 131.849 * T) * D2R, A2 = (53.09 + 479264.290 * T) * D2R, A3 = (313.45 + 481266.484 * T) * D2R;
  sumLon += 3958 * sin(A1) + 1962 * sin((Lp - F) * D2R) + 318 * sin(A2);
  sumLat += -2235 * sin(Lp * D2R) + 382 * sin(A3) + 175 * sin(A1 - F * D2R) + 175 * sin(A1 + F * D2R) +
            127 * sin((Lp - Mp) * D2R) - 115 * sin((Lp + Mp) * D2R);
  double lon = norm360(Lp + sumLon / 1e6 - 0.00478 * sin(moonNode(T))), lat = sumLat / 1e6;
  double e = axisTilt(T), l = lon * D2R, b = lat * D2R;
  return {{atan2(sin(l) * cos(e) - tan(b) * sin(e), cos(l)), asin(sin(b) * cos(e) + cos(b) * sin(e) * sin(l))},
          lon,
          lat,
          385000.56 + sumDist / 1000};
}

double sunAlt(double t, const Site &s) { return altaz(t, s, sunAt(t)).alt; }

double moonAlt(double t, const Site &s) {  // it is close enough to look lower from the ground than from Earth's center
  Moon m = moonAt(t);
  double alt = altaz(t, s, m).alt;
  return alt - asin(6378.14 / m.distKm) * R2D * cos(alt * D2R);
}

double moonElong(double t) { return norm360(moonAt(t).lon - sunAt(t).lon); }

double moonIllum(double t) {
  constexpr double SUN_KM = 149597870.0;
  Moon m = moonAt(t);
  double c = cos(m.lat * D2R) * cos((m.lon - sunAt(t).lon) * D2R);
  return (1 + cos(atan2(SUN_KM * sin(acos(c)), m.distKm - SUN_KM * c))) / 2;
}

double nextPhase(double t, int q) {
  // the Moon gains about 12.19 degrees a day on the Sun
  double want = q * 90.0, x = t + norm360(want - moonElong(t)) / 12.190749 * 86400;
  for (int i = 0; i < 8; i++) {
    double off = fmod(moonElong(x) - want + 540, 360) - 180;
    if (off == 0) break;
    x -= off / 12.190749 * 86400;
  }
  return x > t ? x : nextPhase(t + 5 * 86400, q);
}

double crossing(double (*f)(double, const Site &), const Site &s, double a, double b, double altitude, int dir) {
  constexpr double STEP = 600;
  double before = f(a, s) - altitude;
  for (double x = a + STEP; x <= b + 1; x += STEP) {
    double after = f(x, s) - altitude;
    if (dir > 0 ? before < 0 && after >= 0 : before >= 0 && after < 0) {  // it is in here: close in by halves
      double lo = x - STEP, hi = x;
      for (int i = 0; i < 10; i++) {
        double mid = (lo + hi) / 2;
        ((f(mid, s) - altitude < 0) == (dir > 0) ? lo : hi) = mid;
      }
      return (lo + hi) / 2;
    }
    before = after;
  }
  return 0;
}

Night nightOf(double noon, const Site &s) {
  const double end = noon + 86400;
  for (double depth : {-18., -12.}) {  // fully dark if possible, else the darkest twilight
    const bool full = depth == -18, darkAtNoon = sunAlt(noon, s) < depth;
    double dusk = crossing(sunAlt, s, noon, end, depth, -1);
    double dawn = crossing(sunAlt, s, dusk && !darkAtNoon ? dusk : noon, end + 3600, depth, 1);
    int kind;
    if (darkAtNoon) {
      if (!dawn || dawn >= end) return {noon, end, full ? N_ALL : N_TWILIGHT};
      kind = N_UNTIL;
      dusk = noon;
    } else if (!dusk || (!dawn && sunAlt(end, s) >= depth)) {
      continue;  // a dip of a few minutes is no dark night
    } else {
      kind = dawn ? N_DARK : N_FROM;
    }
    return {dusk, dawn ? dawn : end, full ? kind : N_TWILIGHT};
  }
  return {0, 0, N_NONE};
}

// ---- planets: JPL's approximate Keplerian elements (Standish), good to a few arcminutes this century.
// Size, roundness, tilt, mean longitude, perihelion and node of each orbit, then how much each changes in a century
static const struct {
  double now[6], drift[6];
} ORBITS[] = {
    // Mercury
    {{.38709927, .20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593},
     {.00000037, .00001906, -.00594749, 149472.67411175, .16047689, -.12534081}},
    // Venus
    {{.72333566, .00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255},
     {.00000390, -.00004107, -.00078890, 58517.81538729, .00268329, -.27769418}},
    // Earth
    {{1.00000261, .01671123, -.00001531, 100.46457166, 102.93768193, 0},
     {.00000562, -.00004392, -.01294668, 35999.37244981, .32327364, 0}},
    // Mars
    {{1.52371034, .09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891},
     {.00001847, .00007882, -.00813131, 19140.30268499, .44441088, -.29257343}},
    // Jupiter
    {{5.20288700, .04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909},
     {-.00011607, -.00013253, -.00183714, 3034.74612775, .21252668, .20469106}},
    // Saturn
    {{9.53667594, .05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448},
     {-.00125060, -.00050991, .00193609, 1222.49362201, -.41897216, -.28867794}},
    // Uranus
    {{19.18916464, .04725744, .77263783, 313.23810451, 170.95427630, 74.01692503},
     {-.00196176, -.00004397, -.00242939, 428.48202785, .40805281, .04240589}},
    // Neptune
    {{30.06992276, .00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574},
     {.00026291, .00005105, .00035372, 218.45945325, -.32241464, -.00508664}},
};
constexpr int EARTH = 2;

struct Vec3 {
  double x, y, z;
};

static Vec3 aroundSun(int orbit, double T) {
  double v[6];
  for (int i = 0; i < 6; i++) v[i] = ORBITS[orbit].now[i] + ORBITS[orbit].drift[i] * T;
  double M = norm360(v[3] - v[4]) * D2R, E = M;
  for (int i = 0; i < 8; i++) {  // Kepler's equation. It settles after three or four rounds
    double next = E - (E - v[1] * sin(E) - M) / (1 - v[1] * cos(E));
    if (next == E) break;
    E = next;
  }
  double X = v[0] * (cos(E) - v[1]), Y = v[0] * sqrt(1 - v[1] * v[1]) * sin(E);
  double w = (v[4] - v[5]) * D2R, O = v[5] * D2R, I = v[2] * D2R;
  double sw = sin(w), cw = cos(w), sO = sin(O), cO = cos(O), sI = sin(I), cI = cos(I);
  return {(cw * cO - sw * sO * cI) * X + (-sw * cO - cw * sO * cI) * Y,
          (cw * sO + sw * cO * cI) * X + (-sw * sO + cw * cO * cI) * Y, sw * sI * X + cw * sI * Y};
}

static RaDec planetFrom(const Vec3 &earth, int n, double T) {
  const int orbit = n < EARTH ? n : n + 1;
  Vec3 p = aroundSun(orbit, T);
  double dx = p.x - earth.x, dy = p.y - earth.y, dz = p.z - earth.z;
  p = aroundSun(orbit, T - sqrt(dx * dx + dy * dy + dz * dz) * .0057755 / 36525);  // where it was when its light left
  double x = p.x - earth.x, y = p.y - earth.y, z = p.z - earth.z;
  double l = atan2(y, x) + 1.3969713 * T * D2R, b = atan2(z, sqrt(x * x + y * y)), e = (23.439291 - .0130042 * T) * D2R;
  return {atan2(sin(l) * cos(e) - tan(b) * sin(e), cos(l)), asin(sin(b) * cos(e) + cos(b) * sin(e) * sin(l))};
}

RaDec planetAt(int n, double t) {
  double T = centuries(t);
  return planetFrom(aroundSun(EARTH, T), n, T);
}

void planetsTonight(double a, double b, const Site &s, PlanetRow *out) {
  std::fill(out, out + PLANETS, PlanetRow{0, -90, 0});
  for (double t = a; t <= b; t += 600) {
    if (sunAlt(t, s) > -5) continue;
    const double T = centuries(t);
    const Vec3 earth = aroundSun(EARTH, T);
    for (int n = 0; n < PLANETS; n++) {
      AltAz p = altaz(t, s, planetFrom(earth, n, T));
      if (p.alt > out[n].alt) out[n] = {t, (float)p.alt, (float)p.az};
    }
  }
}

// ---- telescope targets
static double moonGlare(char kind) {  // how much a full Moon spoils each kind
  return kind == 'G' ? 22 : kind == 'N' ? 8 : kind == 'P' ? 4 : 0;
}

int pickTargets(double dusk, double end, const Site &s, Target *out, int cap, float minAlt, int kinds) {
  constexpr int MOST = 40;
  int n = 0;
  cap = std::min(cap, MOST);
  const double mid = (dusk + end) / 2, moonlight = moonIllum(mid), sidereal = siderealTime(dusk);
  const Moon moon = moonAt(mid);
  static double score[MOST];
  for (const Dso &d : DSOS) {
    const char *letter = strchr(DSO_KINDS, d.kind);
    if (letter && !(kinds >> (letter - DSO_KINDS) & 1)) continue;

    // highest when it crosses the meridian, or at one end of the night if it never does
    const RaDec p = {d.ra * 15 * D2R, d.dec * D2R};
    double turn = remainder(p.ra - s.lon * D2R - sidereal, 2 * M_PI);
    if (turn < 0) turn += 2 * M_PI;
    Target best = {&d, dusk, -90, 0};
    for (double t : {dusk, end, dusk + turn / (2 * M_PI) * 86164.09}) {
      if (t > end) continue;
      AltAz a = altaz(t, s, p);
      if (a.alt > best.alt) best = {&d, t, (float)a.alt, (float)a.az};
    }
    if (best.alt < minAlt) continue;

    // high, famous and bright is good; moonlight only ever takes points away
    double points = (best.alt > 70 ? 70 : best.alt) * 0.6 + d.priority * 12;
    double mag = d.mag < NO_MAG ? d.mag : 9;
    if (mag > 6) points -= (mag - 6) * (d.kind == 'P' ? 1.5 : 2.5);
    if (n == cap && points <= score[n - 1]) continue;  // not in the running, so spare the Moon math
    if (moonAlt(best.t, s) > 0) {
      double away = acos(sin(p.dec) * sin(moon.dec) + cos(p.dec) * cos(moon.dec) * cos(p.ra - moon.ra)) * R2D;
      if (away < 20) points -= 40;
      points -= moonlight * moonGlare(d.kind);
    }
    if (n == cap && points <= score[n - 1]) continue;

    int i = n < cap ? n++ : n - 1;
    for (; i > 0 && points > score[i - 1]; i--) {
      out[i] = out[i - 1];
      score[i] = score[i - 1];
    }
    out[i] = best;
    score[i] = points;
  }
  for (int i = 0; i < n; i += 4)
    std::stable_sort(out + i, out + std::min(i + 4, n), [](const Target &a, const Target &b) { return a.t < b.t; });
  return n;
}
