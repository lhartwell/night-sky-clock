// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Turning what the person typed into a place on Earth, with its time zone.
#include <stddef.h>

struct Place {
  double lat, lon;
  char label[48], tz[48];  // tz is empty if the zone is not in the table
};

bool parseCoords(const char *s, double &lat, double &lon);

// Splits "Chicago, IL" into a name to look up and a filter for the answers
struct PlaceQuery {
  char filter[80];
  char url[400];
};
bool geoQuery(const char *text, bool splitAtSpace, PlaceQuery &out);  // splitAtSpace: try "Chicago IL" as well
bool geoPick(const char *json, const char *filter, Place &out);

const char *tzPosix(const char *iana);  // nullptr if unknown
void toAscii(const char *in, char *out, size_t n);
