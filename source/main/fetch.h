// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Everything the clock downloads. Each of these returns false, and leaves the old data alone, if it did not work.
#include "geo.h"
#include "model.h"

bool fetchWeather(double lat, double lon, bool metric, Weather &out);
bool fetchLaunches(bool spacexOnly, Launches &out);
bool fetchScore(Score &out);
bool fetchOrbit(char l1[80], char l2[80]);

enum class Lookup { NO_ANSWER, NOT_FOUND, FOUND };
Lookup fetchPlace(const char *text, Place &out);

int fetchText(const char *url, char *out, int cap);  // how many bytes, or -1
bool parseWeather(const char *json, Weather &out);
