// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "geo.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "json.h"
#include "tz_data.h"

static const char *const STATES[][2] = {
    {"AL", "Alabama"},        {"AK", "Alaska"},         {"AZ", "Arizona"},
    {"AR", "Arkansas"},       {"CA", "California"},     {"CO", "Colorado"},
    {"CT", "Connecticut"},    {"DE", "Delaware"},       {"DC", "District of Columbia"},
    {"FL", "Florida"},        {"GA", "Georgia"},        {"HI", "Hawaii"},
    {"ID", "Idaho"},          {"IL", "Illinois"},       {"IN", "Indiana"},
    {"IA", "Iowa"},           {"KS", "Kansas"},         {"KY", "Kentucky"},
    {"LA", "Louisiana"},      {"ME", "Maine"},          {"MD", "Maryland"},
    {"MA", "Massachusetts"},  {"MI", "Michigan"},       {"MN", "Minnesota"},
    {"MS", "Mississippi"},    {"MO", "Missouri"},       {"MT", "Montana"},
    {"NE", "Nebraska"},       {"NV", "Nevada"},         {"NH", "New Hampshire"},
    {"NJ", "New Jersey"},     {"NM", "New Mexico"},     {"NY", "New York"},
    {"NC", "North Carolina"}, {"ND", "North Dakota"},   {"OH", "Ohio"},
    {"OK", "Oklahoma"},       {"OR", "Oregon"},         {"PA", "Pennsylvania"},
    {"RI", "Rhode Island"},   {"SC", "South Carolina"}, {"SD", "South Dakota"},
    {"TN", "Tennessee"},      {"TX", "Texas"},          {"UT", "Utah"},
    {"VT", "Vermont"},        {"VA", "Virginia"},       {"WA", "Washington"},
    {"WV", "West Virginia"},  {"WI", "Wisconsin"},      {"WY", "Wyoming"},
};

static void trim(char *s) {
  const char *start = s;
  while (isspace((unsigned char)*start)) start++;
  size_t n = strlen(start);
  while (n && isspace((unsigned char)start[n - 1])) n--;
  memmove(s, start, n);
  s[n] = 0;
}

void toAscii(const char *in, char *out, size_t n) {
  static const char PLAIN[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";  // for U+00C0 and up
  size_t k = 0;
  for (auto p = (const unsigned char *)in; *p && k + 1 < n;) {
    if (*p < 128) {
      out[k++] = *p++;
    } else if (*p == 0xC3 && p[1] >= 0x80 && p[1] < 0xC0) {
      out[k++] = PLAIN[p[1] - 0x80];
      p += 2;
    } else {
      out[k++] = '?';
      do p++;
      while ((*p & 0xC0) == 0x80);
    }
  }
  out[k] = 0;
}

bool parseCoords(const char *s, double &lat, double &lon) {
  char *end;
  const double a = strtod(s, &end);
  const size_t gap = strspn(end, " ,;");
  if (end == s || !gap) return false;
  const char *second = end + gap;
  const double b = strtod(second, &end);
  if (end == second || end[strspn(end, " ")]) return false;
  if (!isfinite(a) || !isfinite(b) || fabs(a) > 90 || fabs(b) > 180) return false;
  lat = a;
  lon = b;
  return true;
}

bool geoQuery(const char *text, bool splitAtSpace, PlaceQuery &out) {
  char name[80];
  snprintf(name, sizeof name, "%s", text);
  trim(name);
  char *cut = strchr(name, ',');
  if (splitAtSpace) {
    if (cut) return false;  // the comma has been tried already
    cut = strrchr(name, ' ');
    if (!cut) return false;
  }
  out.filter[0] = 0;
  if (cut) {
    *cut = 0;
    snprintf(out.filter, sizeof out.filter, "%s", cut + 1);
    trim(out.filter);
    trim(name);
  }
  if (strlen(name) < 2) return false;
  const bool zip = strlen(name) == 5 && strspn(name, "0123456789") == 5;
  size_t k = snprintf(out.url, sizeof out.url,
                      "https://geocoding-api.open-meteo.com/v1/search?count=50&language=en&format=json%s&name=",
                      zip && !out.filter[0] ? "&countryCode=US" : "");
  for (auto p = (const unsigned char *)name; *p && k + 4 < sizeof out.url; p++) {
    if (isalnum(*p) || *p == '-' || *p == '.')
      out.url[k++] = *p;
    else
      k += snprintf(out.url + k, sizeof out.url - k, "%%%02X", *p);
  }
  out.url[k] = 0;
  return true;
}

static bool same(const char *a, const char *b) {
  char x[64], y[64];
  toAscii(a, x, sizeof x);
  toAscii(b, y, sizeof y);
  return x[0] && !strcasecmp(x, y);
}

// Does a word like "IL", "Illinois", "UK" or "Spain" describe this result?
static bool fits(const cJSON *result, const char *word) {
  const char *country = jsonText(result, "country_code"), *region = jsonText(result, "admin1");
  if (same(word, "USA") || same(word, "U.S.A.") || same(word, "U.S.")) word = "US";
  if (!strcmp(country, "GB") && (same(word, "UK") || same(word, "England"))) return true;
  if (!strcmp(country, "US"))
    for (auto &state : STATES)
      if (!strcasecmp(word, state[0])) return same(state[1], region);
  return same(word, country) || same(word, jsonText(result, "country")) || same(word, region) ||
         same(word, jsonText(result, "admin2"));
}

static bool fitsAll(const cJSON *result, const char *filter) {
  char words[80], *rest = nullptr;
  snprintf(words, sizeof words, "%s", filter);
  for (char *w = strtok_r(words, ",", &rest); w; w = strtok_r(nullptr, ",", &rest)) {
    trim(w);
    if (*w && !fits(result, w)) return false;
  }
  return true;
}

bool geoPick(const char *json, const char *filter, Place &out) {
  const Json reply = jsonParse(json);
  const cJSON *r;
  cJSON_ArrayForEach(r, cJSON_GetObjectItem(reply.get(), "results")) {
    const double lat = jsonNumber(r, "latitude", NAN), lon = jsonNumber(r, "longitude", NAN);
    if (isnan(lat) || isnan(lon) || !fitsAll(r, filter)) continue;
    const char *region = jsonText(r, strcmp(jsonText(r, "country_code"), "US") ? "country" : "admin1");
    const char *zone = tzPosix(jsonText(r, "timezone"));
    char full[160];
    snprintf(full, sizeof full, "%s%s%s", jsonText(r, "name"), *region ? ", " : "", region);
    out.lat = lat;
    out.lon = lon;
    toAscii(full, out.label, sizeof out.label);
    snprintf(out.tz, sizeof out.tz, "%s", zone ? zone : "");
    return true;
  }
  return false;
}

const char *tzPosix(const char *iana) {
  for (auto &z : ZONES)
    if (!strcmp(z.n, iana)) return z.v;
  return nullptr;
}
