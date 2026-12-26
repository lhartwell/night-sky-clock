// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Upcoming rocket launches, from The Space Devs' Launch Library 2, or from OpenLiftoff when that does not answer,
// and this year's score, from OpenLiftoff.
#include <stddef.h>
#include <stdint.h>

constexpr int MAXL = 6;  // launches kept
constexpr int MAXR = 4;  // rows on the scoreboard

// The numbers that Launch Library uses
enum LaunchStatus { L_GO = 1, L_TBD, L_WON, L_FAIL, L_HOLD, L_FLY, L_PART, L_TBC, L_DEPLOY };
enum LaunchPrecision { L_SECOND, L_MINUTE, L_HOUR, L_MORNING, L_AFTERNOON, L_DAY, L_WEEK, L_MONTH, L_VAGUE };

struct Launch {
  double time;
  uint8_t precision, status;
  float lat, lon;
  bool hasPad;  // lat and lon are known
  char name[40], rocket[24], provider[24], place[36];
};

struct Launches {
  Launch list[MAXL];
  int count;
  double at;  // when the list was made
  bool ok;
};

struct Score {
  bool ok;
  double at;
  int year, total, won;
  int rowCount;
  struct {
    char name[20];
    int n;
  } rows[MAXR];
  int starlinkLaunches, starlinkInOrbit;  // -1 = unknown
};

// Reads the reply a character at a time, so it needs no big buffer however long the reply is.
class LaunchReader {
 public:
  explicit LaunchReader(bool spacexOnly = false) : spacexOnly(spacexOnly) {}
  void feed(const char *p, size_t n) {
    while (n--) read(*p++);
  }
  bool enough() const { return count >= MAXL; }  // the rest can be skipped
  bool finish(Launches &out, double now) const;  // false unless the whole reply arrived and made sense

 private:
  void read(char c);
  void readInString(char c);
  void addCodepoint(unsigned u);
  void open(char c);
  void close(char c);
  void endWord();   // a number, true, false or null is complete
  void gotValue();  // text holds a complete value
  void gotLaunch();
  bool inList() const;
  bool at(const char *path) const;

  struct Level {
    char key[28];
    bool isArray;
  } levels[16] = {};  // 0 the reply, 1 the list, 2 one launch, and so on down
  int depth = 0;
  bool haveKey = false, sawList = false, closed = false, bad = false;

  // the string or word being read
  bool inString = false, readingKey = false, escaped = false;
  int hexLeft = 0;  // digits still to come of a \u0000
  unsigned codepoint = 0;
  char text[96] = {}, word[28] = {};
  int textLen = 0, wordLen = 0;

  // the launch being read
  Launch cur = {};
  char fullName[80] = {}, initials[24] = {};

  const bool spacexOnly;
  double made = 0;
  Launch list[MAXL] = {};
  int count = 0;
};

double isoTime(const char *s);  // 0 if it is not a time
bool parseScore(const char *json, double now, Score &out);
// The ones still worth showing: not finished, and not long past their time
int launchList(const Launches &l, double now, bool spacexOnly, const Launch **out, int cap);
// How far away the pad is, and which way to look. True when a launch could be seen from there in clear weather
bool launchNear(const Launch &l, double lat, double lon, float &km, float &az);
