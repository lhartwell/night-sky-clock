// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The slow work: downloads and sky math. It runs in the background so that the screen never waits.
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "model.h"
#include "settings.h"

// Holds a lock for as long as it exists
class Lock {
 public:
  explicit Lock(SemaphoreHandle_t m, TickType_t wait = portMAX_DELAY) : m(m), held(xSemaphoreTake(m, wait)) {}
  ~Lock() {
    if (held) xSemaphoreGive(m);
  }
  Lock(const Lock &) = delete;
  Lock &operator=(const Lock &) = delete;
  explicit operator bool() const { return held; }

 private:
  const SemaphoreHandle_t m;
  const bool held;
};

// What the worker and the screen both use. Hold a StateLock while touching it
extern State *shared;
struct StateLock : Lock {
  StateLock();
};

bool workerInit(const Config &c);  // false if there is not enough memory
void workerStart();
void workerUse(const Config &c);  // the settings have changed

enum Job : uint32_t {
  JOB_WEATHER = 1,
  JOB_SKY = 2,  // the Sun, Moon, planets and telescope targets for tonight
  JOB_PASSES = 4,
  JOB_TRACK = 8,  // the path of the next good flyover
  JOB_LAUNCHES = 16,
  JOB_EVENTS = 32,
};
void workerAsk(uint32_t jobs);  // do these now instead of when they are next due

// The space station. These wait only a moment if the worker is busy with the orbit
int stationTrack(const Pass &p, const Site &s, TrackPt *out, int cap);  // -1 if it was busy
bool stationNow(double t, const Site &s, IssNow &out);

bool findingPasses();                    // a new list is on its way
int upcomingPasses(Pass *out, int cap);  // the ones not over yet

#ifdef QEMU_TEST  // the self-test calls these directly
void takeNewConfig();
bool useOrbit(const char *l1, const char *l2);
void findPasses(double t);
void findSky(double t);
#endif
