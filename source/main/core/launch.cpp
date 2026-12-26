// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "launch.h"
#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "geo.h"
#include "json.h"

double isoTime(const char *s) {
  int y, mo, d, h, mi, se;
  if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2dZ", &y, &mo, &d, &h, &mi, &se) != 6) return 0;
  if (mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
  y -= mo <= 2;  // count years from March, so that leap days come last
  long era = y / 400, yearOfEra = y - era * 400, dayOfYear = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return (era * 146097. + dayOfEra - 719468) * 86400. + h * 3600 + mi * 60 + se;
}

// ---- names that OpenLiftoff uses where Launch Library has numbers
template <size_t N>
static int indexOf(const char *const (&names)[N], const char *s, int otherwise) {
  for (size_t i = 0; i < N; i++)
    if (!strcasecmp(s, names[i])) return i;
  return otherwise;
}

static int precisionOf(const char *s) {
  static const char *const NAMES[] = {"second", "minute", "hour", "morning", "afternoon", "day", "week", "month"};
  return indexOf(NAMES, s, L_VAGUE);
}

static int statusOf(const char *s) {
  static const char *const NAMES[] = {
      "", "Go", "TBD", "Success", "Failure", "Hold", "In Flight", "Partial Failure", "TBC", "Deployed"};
  return *s ? indexOf(NAMES, s, L_TBD) : L_TBD;
}

// ---- where we are in the reply
static bool isListKey(const char *k) { return !strcmp(k, "results") || !strcmp(k, "launches"); }

bool LaunchReader::inList() const { return depth >= 2 && levels[1].isArray && isListKey(levels[0].key); }

// Compares the keys above the current value with a dotted path, counted from inside one launch
bool LaunchReader::at(const char *path) const {
  for (int i = 2; i < depth; i++) {
    const size_t n = strlen(levels[i].key);
    if (levels[i].isArray || strncmp(path, levels[i].key, n)) return false;
    path += n;
    if (i + 1 < depth && *path++ != '.') return false;
  }
  return !*path;
}

void LaunchReader::gotValue() {
  if (depth == 1 && !strcmp(levels[0].key, "generated_at")) made = isoTime(text);
  if (depth < 3 || !inList()) return;
  const struct {
    const char *path;
    char *out;
    size_t cap;
  } TEXTS[] = {
      {"name", fullName, sizeof fullName},
      {"mission.name", cur.name, sizeof cur.name},
      {"rocket.configuration.name", cur.rocket, sizeof cur.rocket},
      {"pad.location.name", cur.place, sizeof cur.place},
      {"launch_service_provider.name", cur.provider, sizeof cur.provider},
      {"launch_service_provider.abbrev", initials, sizeof initials},
      // the same things in OpenLiftoff's words
      {"mission", cur.name, sizeof cur.name},
      {"vehicle.name", cur.rocket, sizeof cur.rocket},
      {"pad.location", cur.place, sizeof cur.place},
      {"provider.name", cur.provider, sizeof cur.provider},
      {"provider.abbrev", initials, sizeof initials},
  };
  for (auto &t : TEXTS)
    if (at(t.path)) {
      toAscii(text, t.out, t.cap);
      if (t.out == cur.provider && strlen(text) >= 20) cur.provider[0] = 0;  // too long: the initials will do
      return;
    }
  if (at("net")) {
    cur.time = isoTime(text);
  } else if (at("net_precision.id")) {
    cur.precision = atoi(text);
  } else if (at("net_precision")) {
    cur.precision = precisionOf(text);
  } else if (at("status.id")) {
    cur.status = atoi(text);
  } else if (at("status_abbrev")) {
    cur.status = statusOf(text);
  } else if (at("pad.latitude")) {
    cur.lat = atof(text);
    cur.hasPad = true;
  } else if (at("pad.longitude")) {
    cur.lon = atof(text);
  }
}

void LaunchReader::gotLaunch() {
  if (enough() || cur.time <= 0) return;
  char *bar = strstr(fullName, " | ");  // "Falcon 9 | Mission"
  if (!cur.name[0]) snprintf(cur.name, sizeof cur.name, "%s", bar ? bar + 3 : fullName);
  if (!cur.rocket[0] && bar) {
    *bar = 0;
    snprintf(cur.rocket, sizeof cur.rocket, "%s", fullName);
  }
  if (!cur.provider[0]) strcpy(cur.provider, initials);
  if (cur.name[0] && (!spacexOnly || !strcmp(cur.provider, "SpaceX"))) list[count++] = cur;
}

// ---- reading, one character at a time
void LaunchReader::addCodepoint(unsigned u) {  // as UTF-8
  char o[3];
  int n = 0;
  if (u < 0x80) {
    o[n++] = u;
  } else if (u < 0x800) {
    o[n++] = 0xC0 | u >> 6;
    o[n++] = 0x80 | (u & 63);
  } else {
    o[n++] = 0xE0 | u >> 12;
    o[n++] = 0x80 | (u >> 6 & 63);
    o[n++] = 0x80 | (u & 63);
  }
  if (textLen + n >= (int)sizeof text) return;
  memcpy(text + textLen, o, n);
  textLen += n;
}

void LaunchReader::readInString(char c) {
  if (hexLeft) {
    if (!isxdigit((unsigned char)c)) {
      bad = true;
      return;
    }
    codepoint = codepoint << 4 | (isdigit((unsigned char)c) ? c - '0' : (c | 32) - 'a' + 10);
    if (--hexLeft) return;
    if (codepoint < 0xD800 || codepoint > 0xDFFF)
      addCodepoint(codepoint);
    else if (codepoint >= 0xDC00)
      addCodepoint('?');  // a rare character sent as two halves
  } else if (escaped) {
    escaped = false;
    if (c == 'u') {
      hexLeft = 4;
      codepoint = 0;
    } else {
      addCodepoint(strchr("ntrbf", c) ? ' ' : (unsigned char)c);
    }
  } else if (c == '\\') {
    escaped = true;
  } else if (c != '"') {
    if (textLen + 1 < (int)sizeof text) text[textLen++] = c;
  } else {  // the closing quote
    text[textLen] = 0;
    inString = false;
    if (readingKey)
      snprintf(levels[depth - 1].key, sizeof levels[0].key, "%s", text);
    else
      gotValue();
    haveKey |= readingKey;
  }
}

void LaunchReader::open(char c) {
  if (depth >= (int)(sizeof levels / sizeof *levels)) {
    bad = true;
    return;
  }
  if (c == '[' && depth == 1 && isListKey(levels[0].key)) sawList = true;
  if (c == '{' && depth == 2 && inList()) {
    cur = {};
    fullName[0] = initials[0] = 0;
  }
  levels[depth].key[0] = 0;
  levels[depth++].isArray = c == '[';
  haveKey = false;
}

void LaunchReader::close(char c) {
  endWord();
  if (!depth || levels[depth - 1].isArray != (c == ']')) {
    bad = true;
    return;
  }
  haveKey = false;
  closed = --depth == 0;
  if (c == '}' && depth == 2 && inList()) gotLaunch();
}

void LaunchReader::endWord() {
  if (!wordLen) return;
  word[wordLen] = 0;
  wordLen = 0;
  if (!strcmp(word, "null") || !strcmp(word, "true") || !strcmp(word, "false")) return;
  char *end;
  strtod(word, &end);
  if (*end) {
    bad = true;
    return;
  }
  strcpy(text, word);
  gotValue();
}

void LaunchReader::read(char c) {
  if (bad) return;
  if (inString) return readInString(c);
  const bool space = c == ' ' || c == '\n' || c == '\r' || c == '\t';
  if (closed) {
    bad = !space;  // nothing may follow the end
  } else if (space) {
    endWord();
  } else if (c == '"') {
    if (!depth) {
      bad = true;
      return;
    }
    inString = true;
    textLen = 0;
    readingKey = !levels[depth - 1].isArray && !haveKey;
  } else if (c == '{' || c == '[') {
    open(c);
  } else if (c == '}' || c == ']') {
    close(c);
  } else if (c == ',') {
    endWord();
    haveKey = false;
  } else if (c != ':') {
    if (wordLen + 1 < (int)sizeof word)
      word[wordLen++] = c;
    else
      bad = true;
  }
}

bool LaunchReader::finish(Launches &out, double now) const {
  if (bad || !(closed || enough()) || !sawList) return false;
  if (made && now - made > 48 * 3600) return false;
  std::copy(list, list + MAXL, out.list);
  out.count = count;
  out.at = made && made < now ? made : now;
  return out.ok = true;
}

// ---- choosing what to show
int launchList(const Launches &l, double now, bool spacexOnly, const Launch **out, int cap) {
  int n = 0;
  for (int i = 0; l.ok && i < l.count && n < cap; i++) {
    const Launch &x = l.list[i];
    if (x.status == L_WON || x.status == L_FAIL || x.status == L_PART || x.status == L_DEPLOY) continue;
    if (spacexOnly && strcmp(x.provider, "SpaceX")) continue;
    const double linger = x.status == L_FLY || x.status == L_HOLD ? 7200 : 1800;
    if (x.precision <= L_AFTERNOON && now - x.time > linger) continue;
    out[n++] = &x;
  }
  return n;
}

bool launchNear(const Launch &l, double lat, double lon, float &km, float &az) {
  const double R = M_PI / 180, a = lat * R, b = l.lat * R, d = (l.lon - lon) * R;
  km = 6371 * acos(std::clamp(sin(a) * sin(b) + cos(a) * cos(b) * cos(d), -1., 1.));
  az = atan2(sin(d) * cos(b), cos(a) * sin(b) - sin(a) * cos(b) * cos(d)) / R;
  if (az < 0) az += 360;
  return l.hasPad && km <= 500;
}

// ---- the scoreboard
static int countOf(const cJSON *o, const char *key) {  // -1 if it is missing or makes no sense
  const double v = jsonNumber(o, key, -1);
  return v >= 0 && v < 1e8 ? (int)v : -1;
}

bool parseScore(const char *json, double now, Score &out) {
  const Json reply = jsonParse(json);
  if (!reply) return false;
  const cJSON *j = reply.get();
  Score s = {};
  s.year = countOf(j, "year");
  s.total = countOf(j, "total");
  s.won = countOf(cJSON_GetObjectItem(j, "outcomes"), "success");
  s.at = isoTime(jsonText(j, "generated_at"));
  if (!s.at || s.at > now) s.at = now;

  const cJSON *who;
  cJSON_ArrayForEach(who, cJSON_GetObjectItem(j, "by_provider")) {
    if (s.rowCount >= MAXR) break;
    const char *name = jsonText(who, "name"), *key = jsonText(who, "key");
    const int n = countOf(who, "count");
    if (!*name || n < 0) continue;
    auto &row = s.rows[s.rowCount++];
    row.n = n;
    if (strlen(name) > 16 && *key && strlen(key) <= 6) {  // too long: use the initials
      int k = 0;
      do row.name[k] = toupper((unsigned char)key[k]);
      while (key[k++]);
    } else {
      toAscii(name, row.name, sizeof row.name);
    }
  }
  const cJSON *starlink = cJSON_GetObjectItem(j, "starlink");
  s.starlinkLaunches = countOf(starlink, "launches_ytd");
  s.starlinkInOrbit = countOf(cJSON_GetObjectItem(cJSON_GetObjectItem(starlink, "constellation"), "total"), "in_orbit");
  if (s.starlinkInOrbit < 0) s.starlinkInOrbit = countOf(starlink, "active_in_orbit");
  s.ok = s.year > 2000 && s.total >= 0 && s.won >= 0 && s.won <= s.total && s.rowCount > 0 && now - s.at < 14 * 86400;
  if (s.ok) out = s;
  return s.ok;
}
