// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Where things are in the sky: Sun, Moon, planets, telescope targets and the space station. All times are Unix seconds.
#include <stdint.h>
#include <time.h>

constexpr double D2R = 0.017453292519943295, R2D = 57.29577951308232;

struct Site {
  double lat, lon, altKm;
};

struct RaDec {
  double ra, dec;  // radians
};

struct AltAz {
  double alt, az;  // degrees
};

struct Sun : RaDec {
  double lon;  // degrees along the ecliptic
};

struct Moon : RaDec {
  double lon, lat, distKm;
};

double siderealTime(double t);  // at Greenwich, in radians
AltAz altaz(double t, const Site &s, RaDec p);
double separation(RaDec a, RaDec b);  // degrees between two places in the sky

Sun sunAt(double t);
Moon moonAt(double t);
double sunAlt(double t, const Site &s);
double moonAlt(double t, const Site &s);
double moonElong(double t);         // 0..360, along the ecliptic
double moonIllum(double t);         // 0..1
double nextPhase(double t, int q);  // q: 0 new, 1 first quarter, 2 full, 3 last quarter

// The next time f passes the given altitude between a and b. dir +1 going up, -1 going down. 0 if it does not
double crossing(double (*f)(double, const Site &), const Site &s, double a, double b, double altitude, int dir);

// The dark part of the 24 hours from noon. Near the poles it may never start, never end, or not come at all
enum NightKind {
  N_DARK,      // the usual: dark from dusk to dawn
  N_ALL,       // dark the whole time
  N_UNTIL,     // dark already at noon
  N_FROM,      // still dark at the next noon
  N_TWILIGHT,  // never fully dark
  N_NONE       // too bright all along
};

struct Night {
  double dusk, dawn;
  int kind;
};
Night nightOf(double noon, const Site &s);

constexpr int PLANETS = 7;
extern const char *const PLANET_NAMES[PLANETS];  // Mercury .. Neptune
RaDec planetAt(int n, double t);

struct PlanetRow {  // the highest point in the dark part of the night; alt < 0 = not up
  double t;
  float alt, az;
};
void planetsTonight(double a, double b, const Site &s, PlanetRow *out);

// ---- telescope targets
#define DSO_KINDS "NGCOPS"    // nebula, galaxy, open cluster, globular cluster, planetary nebula, stars
constexpr float NO_MAG = 90;  // a magnitude of this or more means none is listed

struct Dso {
  const char *id, *name;
  float ra, dec;  // hours, degrees
  char kind;
  uint8_t priority;
  float mag;
};

struct Target {
  const Dso *d;
  double t;  // when it is highest
  float alt, az;
};
// The best targets first, in groups of four; each group is in time order. kinds: one bit for each letter of DSO_KINDS
int pickTargets(double dusk, double end, const Site &s, Target *out, int cap, float minAlt, int kinds);

// ---- the International Space Station
struct Pass {
  double start, peak, end;
  float azStart, azPeak, azEnd, altPeak, mag;
  bool good;
  bool day;  // in daylight, so almost never visible
};

struct TrackPt {
  float az, alt;
  bool lit;
};

struct IssNow {
  float az, alt, mag;
  bool lit;
};

struct Limits {  // what counts as a good flyover
  float minAlt, maxMag;
  int minSec;
};

bool passGood(const Pass &p, const Limits &l);
bool issSetTle(const char *l1, const char *l2);  // the orbit, as two lines of text. false if it is damaged
double issEpoch();                               // when that orbit was measured, 0 if there is none
bool issLook(double t, const Site &s, IssNow &o);
// Lists the passes the naked eye can see. cap includes up to dayMax daytime ones. rest() is called regularly
int issPasses(double t0, double days, const Site &s, const Limits &l, Pass *out, int cap, void (*rest)(), int dayMax);
int issTrack(const Pass &p, const Site &s, TrackPt *out, int cap);

const char *compass(float az);
