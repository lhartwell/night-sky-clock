// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "worker.h"
#include <algorithm>
#include <atomic>
#include <math.h>
#include <new>
#include <string.h>
#include "esp_log.h"
#include "fetch.h"
#include "rules.h"
#include "timetext.h"
#include "timing.h"
#include "wifi.h"

#ifdef QEMU_TEST
#define TESTABLE
#else
#define TESTABLE static
#endif

static const char *TAG = "worker";
constexpr double SITE_KM = 0.12;  // height above the sea; it hardly matters

State *shared;
static SemaphoreHandle_t stateMutex, orbitMutex;  // to take both, take the orbit first
static Config cfg;                                // the worker's own copy
static Config newConfig;                          // the next one, under stateMutex
static std::atomic<bool> haveNewConfig, searching;
static std::atomic<uint32_t> asked;

StateLock::StateLock() : Lock(stateMutex) {}

bool workerInit(const Config &c) {
  shared = new (std::nothrow) State();
  stateMutex = xSemaphoreCreateMutex();
  orbitMutex = xSemaphoreCreateMutex();
  if (!shared || !stateMutex || !orbitMutex) return false;
  State &s = *shared;
  s.nextGood = s.alertPass = s.battery = -1;
  s.site = {c.lat, c.lon, SITE_KM};
  s.located = c.located;
  s.tzOk = c.tz[0];
  strcpy(s.label, c.label);
  strcpy(s.place, c.place);
  s.metric = c.metric;
  s.limits = c.limits;
  cfg = c;
  return true;
}

void workerUse(const Config &c) {
  StateLock lock;
  newConfig = c;
  haveNewConfig = true;
}

TESTABLE void takeNewConfig() {
  if (!haveNewConfig) return;
  StateLock lock;
  cfg = newConfig;
  haveNewConfig = false;
}

void workerAsk(uint32_t jobs) { asked |= jobs; }
static bool take(Job job) { return asked.fetch_and(~job) & job; }  // true once for each time it was asked

// ---- the space station
static void breathe() {  // lets the screen use the orbit now and then during a long search
  xSemaphoreGive(orbitMutex);
  pause(3);
  xSemaphoreTake(orbitMutex, portMAX_DELAY);
}

int stationTrack(const Pass &p, const Site &s, TrackPt *out, int cap) {
  Lock orbit(orbitMutex, pdMS_TO_TICKS(60));
  return orbit ? issTrack(p, s, out, cap) : -1;
}

bool stationNow(double t, const Site &s, IssNow &out) {
  Lock orbit(orbitMutex, pdMS_TO_TICKS(60));
  return orbit && issLook(t, s, out);
}

bool findingPasses() { return searching || (asked & JOB_PASSES); }

int upcomingPasses(Pass *out, int cap) {
  const double now = unixNow();
  int n = 0;
  StateLock lock;
  for (int i = 0; i < shared->passCount && n < cap; i++)
    if (shared->passes[i].end >= now) out[n++] = shared->passes[i];
  return n;
}

TESTABLE bool useOrbit(const char *l1, const char *l2) {
  Lock orbit(orbitMutex);
  if (!issSetTle(l1, l2)) return false;
  StateLock lock;
  shared->orbitOk = true;
  shared->orbitEpoch = issEpoch();
  return true;
}

TESTABLE void findPasses(double t) {
  static Pass found[MAXPS];
  static TrackPt track[MAXTRACK];
  const int64_t started = millis();
  searching = true;
  int n, next = -1, points = 0;
  {
    Lock orbit(orbitMutex);
    n = issPasses(t - 600, 10, shared->site, shared->limits, found, cfg.dayPasses ? MAXPS : MAXP, breathe,
                  cfg.dayPasses ? DAYP : 0);
    for (int i = 0; i < n && next < 0; i++)
      if (found[i].good && found[i].end > t) next = i;
    if (next >= 0) points = issTrack(found[next], shared->site, track, MAXTRACK);
  }
  {
    StateLock lock;
    State &s = *shared;
    std::copy(found, found + n, s.passes);
    s.passCount = n;
    s.nextGood = markGood(s.passes, n, s.limits, t);
    if (s.nextGood != next) workerAsk(JOB_TRACK);  // the limits were changed during the search
    std::copy(track, track + points, s.track);
    s.trackCount = points;
    s.searched = t;
  }
  searching = false;
  ESP_LOGI(TAG, "%d passes, next good %d, took %lld ms", n, next, millis() - started);
}

static void retrack() {  // another flyover is the next good one now: draw its path
  static TrackPt track[MAXTRACK];
  Pass p;
  int next, points = 0;
  {
    StateLock lock;
    next = shared->nextGood;
    if (next >= 0) p = shared->passes[next];
  }
  if (next >= 0) {
    Lock orbit(orbitMutex);
    points = issTrack(p, shared->site, track, MAXTRACK);
  }
  StateLock lock;
  if (shared->nextGood != next) return workerAsk(JOB_TRACK);  // it changed again
  std::copy(track, track + points, shared->track);
  shared->trackCount = points;
}

// ---- tonight's sky
// The noon that tonight's night follows. After midnight that is yesterday's, until the Sun is up
static double noonBefore(double t, const Site &site) {
  struct tm m = localTime(t);
  const bool morning = m.tm_hour < 12;
  m.tm_hour = 12;
  m.tm_min = m.tm_sec = 0;
  m.tm_isdst = -1;
  const double noon = mktime(&m);
  if (!morning) return noon;
  const double sunrise = crossing(sunAlt, site, noon - DAY, noon, -0.833, 1);
  return sunrise == 0 || t < sunrise ? noon - DAY : noon;
}

TESTABLE void findSky(double t) {
  static Sky k;
  constexpr double HORIZON = -0.833;  // where a rising edge shows, bent by the air
  const Site site = shared->site;
  const double noon = noonBefore(t, site), nextNoon = noon + DAY;
  k = {};
  k.sunset = crossing(sunAlt, site, noon, nextNoon, HORIZON, -1);
  k.sunrise = crossing(sunAlt, site, noon, nextNoon, HORIZON, 1);
  const Night night = nightOf(noon, site);
  k.dusk = night.dusk;
  k.dawn = night.dawn;
  k.night = night.kind;
  k.moonrise = crossing(moonAlt, site, t, t + 25 * HOUR, HORIZON, 1);
  k.moonset = crossing(moonAlt, site, t, t + 25 * HOUR, HORIZON, -1);
  for (int q = 0; q < 4; q++) k.phases[q] = nextPhase(t, q);

  if (k.dusk > 0) {  // targets for the time from full darkness until bedtime; after that, for what is left of the night
    const double from = std::max(k.dusk, t);
    double until = cfg.scope.until >= 18 ? k.dawn : std::min(k.dawn, noon + cfg.scope.until * HOUR);
    if (until < from + 30 * MINUTE) until = std::max(k.dawn, from);
    k.targetCount = pickTargets(from, until, site, k.targets, TARGETS, cfg.scope.minAlt, cfg.scope.kinds);
  }
  // this skips times when the Sun is up, so it works at the poles as well
  planetsTonight(std::max(k.sunset ? k.sunset : noon, t), k.sunset && k.sunrise > k.sunset ? k.sunrise : nextNoon, site,
                 k.planets);
  k.ok = true;
  StateLock lock;
  shared->sky = k;
}

static void findEvents(double t) {
  static SkyEv found[MAXEV];
  const int64_t started = millis();
  const int n = computeEvents(t, shared->site, found, MAXEV, [] { vTaskDelay(1); });
  ESP_LOGI(TAG, "%d events, took %lld ms", n, millis() - started);
  StateLock lock;
  std::copy(found, found + n, shared->events);
  shared->eventCount = n;
  shared->eventsOk = true;
}

// ---- downloads. Each one keeps count of failed tries in a row, and returns how many minutes to wait before the next
static double getWeather() {
  static Weather w;
  const bool metric = cfg.metric, ok = fetchWeather(cfg.lat, cfg.lon, metric, w);
  ESP_LOGI(TAG, "weather %s", ok ? "ok" : "failed");
  StateLock lock;
  if (ok) {
    shared->weather = w;
    shared->metric = metric;  // together, so that the numbers always match their units
  }
  int &misses = shared->weatherMisses;
  misses = ok ? 0 : std::min(misses + 1, 4);
  return ok ? 15 : (1 << misses) / 2;  // after a failure 1, 2, 4, then 8 minutes
}

static double getOrbit() {
  char l1[80], l2[80];
  const bool ok = fetchOrbit(l1, l2);
  ESP_LOGI(TAG, "orbit %s", ok ? "ok" : "failed");
  if (ok && useOrbit(l1, l2)) {
    saveOrbit(l1, l2);
    workerAsk(JOB_PASSES);
  }
  StateLock lock;
  int &misses = shared->orbitMisses;
  misses = ok ? 0 : misses + 1;
  return ok ? 12 * 60 : misses < MISSES_DOWN ? 5 : 30;
}

static double getLaunches(double t) {  // the free limit is 15 an hour
  static Launches l;
  const bool ok = fetchLaunches(cfg.spacex, l);
  StateLock lock;
  int &misses = shared->launchMisses;
  misses = ok ? 0 : misses + 1;
  if (!ok) return misses < MISSES_DOWN ? 5 : 15;
  shared->launches = l;
  const Launch *next;
  const bool soon = launchList(l, t, cfg.spacex, &next, 1) && next->precision <= L_HOUR && fabs(next->time - t) < HOUR;
  return soon ? 10 : 60;
}

static double getScore() {
  static Score s;
  const bool ok = fetchScore(s);
  ESP_LOGI(TAG, "scoreboard %s", ok ? "ok" : "failed");
  StateLock lock;
  int &misses = shared->scoreMisses;
  misses = ok ? 0 : misses + 1;
  if (ok) shared->score = s;
  return ok ? 6 * 60 : misses < MISSES_DOWN ? 5 : 30;
}

static void dropStaleFacts(double t) {  // better nothing than something wrong
  StateLock lock;
  State &s = *shared;
  if (t - s.weather.at > 3 * HOUR) s.weather.ok = false;
  if (s.launches.ok && t - s.launches.at > LIST_MAX) s.launches.ok = false;
  if (t - s.score.at > SCORE_MAX) s.score.ok = false;
  if (s.orbitOk && t - s.orbitEpoch > ORBIT_MAX) {
    ESP_LOGW(TAG, "orbit too old to trust");
    s.orbitOk = false;
    s.passCount = s.trackCount = 0;
    s.nextGood = -1;
  }
}

static void findPlace() {  // turns what the person typed into a location
  static Place p;
  const Lookup result = fetchPlace(cfg.place, p);
  ESP_LOGI(TAG, "place lookup %d", (int)result);
  if (result == Lookup::NO_ANSWER) return;
  if (result == Lookup::FOUND) {
    savePlace(p);
    cfg.lat = p.lat;
    cfg.lon = p.lon;
    cfg.located = true;
  }
  StateLock lock;
  if (result == Lookup::NOT_FOUND) {
    shared->placeMissing = 1;
    return;
  }
  shared->site = {p.lat, p.lon, SITE_KM};
  strcpy(shared->label, p.label);
  strcpy(shared->weather.tz, p.tz);  // the main loop picks the time zone up from here
  shared->located = true;
  shared->placeMissing = -1;
}

static bool passesAreOld(double t) {
  StateLock lock;
  const State &s = *shared;
  const bool nextIsOver = s.nextGood >= 0 && s.passes[s.nextGood].end < t;
  return nextIsOver || t - s.searched > 6 * HOUR;
}

static void workerTask(void *) {
  Timer place, weather, orbit, launches, score, sky, events;
  char l1[80], l2[80];
  if (loadOrbit(l1, l2) && useOrbit(l1, l2)) workerAsk(JOB_PASSES);

  for (;; pause(1000)) {
    takeNewConfig();
    if (!cfg.located) {
      if (wifiUp() && !shared->placeMissing && place.due()) {
        findPlace();
        place.againMs(20000);
      }
      if (!cfg.located) continue;
    }
    if (!clockIsSet()) continue;

    const double t = unixNow();
    dropStaleFacts(t);
    // The quick and important things go first
    if (wifiUp() && (take(JOB_WEATHER) || weather.due())) weather.again(getWeather());
    if (shared->tzOk && (take(JOB_SKY) || sky.due())) {
      findSky(t);
      sky.again(10);
    }
    if (wifiUp() && orbit.due()) orbit.again(getOrbit());
    if (wifiUp() && pageOn(cfg.pageMask, P_LAUNCH) && (take(JOB_LAUNCHES) || launches.due()))
      launches.again(getLaunches(t));
    if (wifiUp() && pageOn(cfg.pageMask, P_SCORE) && score.due()) score.again(getScore());
    if (take(JOB_TRACK)) retrack();
    if (shared->orbitOk && (take(JOB_PASSES) || passesAreOld(t))) findPasses(t);
    if (shared->tzOk && (take(JOB_EVENTS) || events.due())) {
      findEvents(t);
      events.again(12 * 60);
    }
  }
}

void workerStart() { xTaskCreatePinnedToCore(workerTask, "worker", 24576, nullptr, 1, nullptr, 0); }
