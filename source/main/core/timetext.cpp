// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "timetext.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char *const DAYS[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char *const MONTHS[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

__attribute__((format(printf, 1, 2))) static Label label(const char *fmt, ...) {
  Label l;
  va_list a;
  va_start(a, fmt);
  vsnprintf(l.s, sizeof l.s, fmt, a);
  va_end(a);
  return l;
}

static int hour12(int h) { return (h + 11) % 12 + 1; }
static const char *amPm(int h) { return h < 12 ? "AM" : "PM"; }

struct tm localTime(double t) {
  time_t x = (time_t)t;
  struct tm m;
  localtime_r(&x, &m);
  return m;
}

long minuteKey(const struct tm &m) { return ((long)m.tm_year * 366 + m.tm_yday) * 1440 + m.tm_hour * 60 + m.tm_min; }

Label digits(int h, int m, bool h24) { return h24 ? label("%02d:%02d", h, m) : label("%d:%02d", hour12(h), m); }

Label timeOfDay(int h, int m, bool h24) {
  return h24 ? label("%02d:%02d", h, m) : label("%d:%02d %s", hour12(h), m, amPm(h));
}

Label hourText(int h, bool h24) {
  h %= 24;
  return h24 ? label("%02d:00", h) : label("%d %s", hour12(h), amPm(h));
}

Label timeText(double t, bool h24) {
  if (t <= 0) return {"--"};
  struct tm m = localTime(t + 30);
  return timeOfDay(m.tm_hour, m.tm_min, h24);
}

Label dateText(const struct tm &m) { return label("%s, %s %d", DAYS[m.tm_wday], MONTHS[m.tm_mon], m.tm_mday); }

static int dayNumber(double t) {
  struct tm m = localTime(t);
  m.tm_hour = 12;
  m.tm_min = m.tm_sec = 0;
  m.tm_isdst = -1;
  return (int)(mktime(&m) / 86400);
}

Label dayName(double t, double now) {
  int ahead = dayNumber(t) - dayNumber(now);
  return ahead == 0 ? Label{"Today"} : ahead == 1 ? Label{"Tomorrow"} : dateText(localTime(t));
}

Label countdown(double seconds) {
  long v = seconds < 0 ? 0 : (long)seconds;
  if (v >= 86400) return label("%ldd %ldh", v / 86400, v % 86400 / 3600);
  if (v >= 3600) return label("%ldh %ldm", v / 3600, v % 3600 / 60);
  return label("%ld:%02ld", v / 60, v % 60);
}

Label minSec(double seconds) {
  long v = seconds < 0 ? 0 : lround(seconds);
  return label("%ld:%02ld", v / 60, v % 60);
}

// Reads "9:05 AM" or "10 PM" at p. Returns what follows it, or nullptr if it is something else
static const char *readTime(const char *p, int &h, int &m) {
  const char *start = p;
  h = m = 0;
  while (*p >= '0' && *p <= '9' && p - start < 3) h = h * 10 + *p++ - '0';
  if (*p == ':' && p[1] && p[2]) {
    m = (p[1] - '0') * 10 + p[2] - '0';
    p += 3;
  }
  if (p[0] != ' ' || (p[1] != 'A' && p[1] != 'P') || p[2] != 'M' || h < 1 || h > 12 || m >= 60) return nullptr;
  h = h % 12 + (p[1] == 'P' ? 12 : 0);
  return p + 3;
}

void to24(const char *in, char *out, int n) {
  int k = 0;
  for (const char *p = in; *p && k < n - 1;) {
    int h, m;
    bool wordStart = *p >= '0' && *p <= '9' && (p == in || p[-1] == ' ');
    if (const char *after = wordStart ? readTime(p, h, m) : nullptr) {
      Label t = timeOfDay(h, m, true);
      for (const char *c = t.s; *c && k < n - 1;) out[k++] = *c++;
      p = after;
    } else {
      out[k++] = *p++;
    }
  }
  out[k] = 0;
}
