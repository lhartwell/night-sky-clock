// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Everything the clock knows, in one place. The background worker fills it in and the screen draws it.
#include "astro.h"
#include "events.h"
#include "launch.h"

#define VERSION "v22"
#define BUILT "Dec 26, 2026"

constexpr double MINUTE = 60, HOUR = 3600, DAY = 86400;
constexpr double CLOCK_SET = 1790000000;  // any time before this means the clock has not been set yet

// How long downloaded facts are trusted, in seconds
constexpr double ORBIT_WARN = 5 * DAY, ORBIT_MAX = 14 * DAY;
constexpr double LIST_WARN = 3 * HOUR, LIST_MAX = 48 * HOUR;
constexpr double SCORE_WARN = 2 * DAY, SCORE_MAX = 14 * DAY;

constexpr int MAXP = 16;             // flyovers kept
constexpr int DAYP = 12;             // plus this many daytime ones, when asked for
constexpr int MAXPS = MAXP + DAYP;
constexpr int MAXTRACK = 90;         // points along one flyover
constexpr int TARGETS = 40;          // telescope targets
constexpr int ROWS_SHOWN = 6;        // flyovers listed on the clock and on the phone
constexpr int MISSES_DOWN = 3;       // failed tries in a row before a service is called down

enum PageNumber {
  P_CLOCK, P_ISS, P_PASSES, P_WX, P_MOON, P_TONIGHT, P_EVENTS, P_PLANETS, P_LAUNCH, P_SCORE,
  SKY_PAGES,  // the pages above can cycle by themselves; the ones below never do
  P_CHIME = SKY_PAGES, P_SETUP, P_ABOUT,
  P_COUNT
};
constexpr int ALL_SKY = (1 << SKY_PAGES) - 1;

constexpr int THEMES = 6, T_RED = 3, T_CUSTOM = 5;
constexpr int KINDS = 6, ALL_KINDS = (1 << KINDS) - 1;  // kinds of telescope target
constexpr int ALARM_MSGS = 6;    // ready-made ones; number ALARM_MSGS is the person's own
constexpr int ALARM_STYLES = 9;
constexpr int ALERT_SOUNDS = 6;  // 0 chime, 1 beep, then the four space sounds

struct Hour {
  uint32_t t;
  float temp;
  uint8_t cloud, code;
  bool day;
};

struct Weather {
  bool ok;
  uint32_t at;
  float temp, feels, hi, lo, wind;
  int humidity, cloud, code;
  bool day;
  char tz[48];
  int hourCount;
  Hour hours[180];
};

struct Sky {
  bool ok;
  double sunrise, sunset, dusk, dawn, moonrise, moonset, phases[4];
  Target targets[TARGETS];
  int targetCount, night;
  PlanetRow planets[7];
};

struct ScopeSet {
  int minAlt;
  int until;  // hours after noon; 18 = until dawn
  int kinds;  // one bit for each letter of DSO_KINDS
};

// Flyover sounds: silent until a time, during quiet hours, or off for good
struct Quiet {
  double until;
  bool nightly;
  uint8_t from, to;
  bool off;
};

// Flyovers the person switched on or off by hand; everything else follows autoGood.
// Picks and Alarm are saved in flash exactly as they are, so their layout must not change.
struct Pick {
  uint32_t t;
  uint8_t on;
};

struct Picks {
  Pick list[MAXP];
  uint8_t count;
};

struct Alerts {
  int lead;  // minutes of warning
  bool autoGood;
  uint8_t sound;
  Picks picks;
};

enum Repeat { R_DAILY, R_WEEKDAYS, R_WEEKENDS, R_ONCE, REPEATS };

struct Alarm {
  bool on;
  uint8_t hour, minute, repeat, style, minutes, message;
};

struct State {
  // right now
  double now;
  bool timeOk, tzOk, wifiOk, located;
  int placeMissing;  // 1 = the place was not found, -1 = just found
  Site site;
  char label[48], place[64], ip[16];
  int battery;  // percent, -1 unknown
  bool charging;
  int freeKb;
  long uptime;  // seconds

  // what the worker found out. "misses" counts failed tries in a row
  Weather weather;
  int weatherMisses;
  Sky sky;
  bool orbitOk;
  double orbitEpoch;
  int orbitMisses;
  Pass passes[MAXPS];
  int passCount, nextGood, alertPass;  // nextGood and alertPass are places in the list, or -1
  double searched;                     // when the list was made
  TrackPt track[MAXTRACK], alertTrack[MAXTRACK];
  int trackCount, alertTrackCount;
  IssNow live;
  bool liveOk;
  SkyEv events[MAXEV];
  int eventCount;
  bool eventsOk;
  Launches launches;
  int launchMisses;
  Score score;
  int scoreMisses;

  // the person's choices
  Limits limits;
  Quiet quiet;
  Alerts alerts;
  Alarm alarm;
  char ownMsg[32];
  ScopeSet scope;
  int theme, pageMask;
  bool metric, h24, spacex;

  // what is on the screen
  int page, listPage;
  bool red;
  const char *toast;
  bool alert;  // full-screen flyover alert
  bool hello;  // after setup: the address and a code to scan
  bool ringing;
  double ringEnd;
};
