// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Dates and times in words. Each function returns its text by value: timeText(t, true).s
#include <time.h>

extern const char *const DAYS[7], *const MONTHS[12];

struct Label {
  char s[32];
};

struct tm localTime(double t);
long minuteKey(const struct tm &m);           // one number for each minute, to tell minutes apart
Label digits(int h, int m, bool h24);         // 6:05 or 18:05, without AM or PM
Label timeOfDay(int h, int m, bool h24);      // 6:05 PM or 18:05
Label hourText(int h, bool h24);              // 6 PM or 18:00
Label timeText(double t, bool h24);           // to the nearest minute; "--" if there is no time
Label dateText(const struct tm &m);           // Thu, Dec 24
Label dayName(double t, double now);          // Today, Tomorrow, or the date
Label countdown(double seconds);              // 2d 12h, 3h 5m or 8:32
Label minSec(double seconds);                 // 6:05
void to24(const char *in, char *out, int n);  // rewrites times like "10 PM" or "9:05 AM" inside a sentence
