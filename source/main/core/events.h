// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Everything on the "Coming up" page, worked out on the clock for the place and time zone it is set to.
#include "astro.h"

constexpr int MAXEV = 32;

enum EventKind : char { EV_METEORS, EV_PLANET, EV_PAIR, EV_SEASON, EV_ECLIPSE, EV_MOON };

struct SkyEv {
  double t, until;  // until: when it is over and drops off the list
  EventKind kind;
  char title[30], detail[44];
};

// All events for the next year, then the next solar and lunar eclipse seen from here however far off. In time order
int computeEvents(double now, const Site &s, SkyEv *out, int cap, void (*rest)());
