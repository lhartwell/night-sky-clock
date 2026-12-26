// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nvs.h"
#include "rules.h"

namespace {
// The clock's corner of the flash memory. It is closed, and anything written is made permanent, when this goes away
class Flash {
 public:
  explicit Flash(bool writing) : writing(writing) { ok = !nvs_open("sky", writing ? NVS_READWRITE : NVS_READONLY, &h); }
  ~Flash() {
    if (ok && writing) nvs_commit(h);
    if (ok) nvs_close(h);
  }
  explicit operator bool() const { return ok; }

  // These leave the value alone if nothing is saved, and return whether something was
  bool get(const char *key, uint8_t &v) { return ok && !nvs_get_u8(h, key, &v); }
  bool get(const char *key, uint16_t &v) { return ok && !nvs_get_u16(h, key, &v); }
  bool get(const char *key, uint32_t &v) { return ok && !nvs_get_u32(h, key, &v); }
  bool get(const char *key, bool &v) {
    uint8_t b;
    return get(key, b) && (v = b, true);
  }
  template <size_t N>
  bool get(const char *key, char (&v)[N]) {
    size_t n = N;
    return ok && !nvs_get_str(h, key, v, &n);
  }
  template <class T>
  bool getStruct(const char *key, T &v) {
    T saved;
    size_t n = sizeof saved;
    if (!ok || nvs_get_blob(h, key, &saved, &n) || n != sizeof saved) return false;
    v = saved;
    return true;
  }

  void set(const char *key, uint8_t v) {
    if (ok) nvs_set_u8(h, key, v);
  }
  void set(const char *key, uint16_t v) {
    if (ok) nvs_set_u16(h, key, v);
  }
  void set(const char *key, uint32_t v) {
    if (ok) nvs_set_u32(h, key, v);
  }
  void set(const char *key, bool v) { set(key, (uint8_t)v); }
  void set(const char *key, const char *v) {
    if (ok) nvs_set_str(h, key, v);
  }
  void set(const char *key, double v) {
    char b[24];
    snprintf(b, sizeof b, "%.5f", v);
    set(key, b);
  }
  template <class T>
  void setStruct(const char *key, const T &v) {
    if (ok) nvs_set_blob(h, key, &v, sizeof v);
  }
  void erase(const char *key) {
    if (ok) nvs_erase_key(h, key);
  }

 private:
  nvs_handle_t h = 0;
  bool ok;
  const bool writing;
};

struct Reader : Flash {
  Reader() : Flash(false) {}
  // A small number, or the usual value if it is missing or makes no sense
  int number(const char *key, int lo, int hi, int usual) {
    uint8_t v = usual;
    return get(key, v) && v >= lo && v <= hi ? v : usual;
  }
};

struct Writer : Flash {
  Writer() : Flash(true) {}
};
}  // namespace

// Settings that older versions saved in another way
static void loadOlder(Reader &f, Config &c) {
  uint8_t v;
  if (f.get("sky", v)) c.pageMask = v | 1 << P_LAUNCH | 1 << P_SCORE;     // when there were 8 pages
  if (f.get("skind", v) && v && v < KINDS) c.scope.kinds = 1 << (v - 1);  // one kind of target, before version 18
  if (f.get("autos", v)) c.cycleSeconds = v * 5;
}

bool loadConfig(Config &c) {
  c = Config();
  Reader f;
  if (!f) return false;
  loadOlder(f, c);

  f.get("ssid", c.ssid);
  f.get("pass", c.pass);

  char lat[24] = "", lon[24] = "";
  f.get("lat", lat);
  f.get("lon", lon);
  c.located = lat[0];
  c.lat = atof(lat);
  c.lon = atof(lon);
  f.get("place", c.place);
  f.get("label", c.label);
  f.get("tz", c.tz);
  if (c.located && !c.label[0]) snprintf(c.label, sizeof c.label, "%.2f, %.2f", c.lat, c.lon);
  f.get("metric", c.metric);
  f.get("h24", c.h24);

  c.theme = f.number("theme", 0, 255, c.theme) % THEMES;
  c.brightness = f.number("bright", 10, 100, c.brightness);
  c.look = f.number("look", 0, 255, c.look) % 3;
  f.get("cbg", c.customBg);
  f.get("ctx", c.customText);
  c.turn = f.number("turn", 0, 255, c.turn) & 3;
  f.get("rauto", c.autoRotate);
  f.get("rmap", c.rotations);

  f.get("sky2", c.pageMask);
  c.pageMask = (c.pageMask | 1 << P_CLOCK) & ALL_SKY;
  c.home = f.number("home", 0, 255, c.home) % SKY_PAGES;
  if (!pageOn(c.pageMask, c.home)) c.home = P_CLOCK;
  f.get("auto", c.cycle);
  f.get("autos2", c.cycleSeconds);
  if (c.cycleSeconds < 3 || c.cycleSeconds > 3600) c.cycleSeconds = 15;

  c.limits.minAlt = f.number("galt", 10, 80, 40);
  c.limits.maxMag = (f.number("gmag", 65, 120, 85) - 100) / 10.f;
  c.limits.minSec = f.number("gdur", 0, 60, 0) * 10;
  c.alerts.lead = f.number("lead", 1, 30, c.alerts.lead);
  c.alerts.sound = f.number("beep", 0, ALERT_SOUNDS - 1, c.alerts.sound);
  f.get("agood", c.alerts.autoGood);
  if (Picks k; f.getStruct("picks", k) && k.count <= MAXP) c.alerts.picks = k;
  f.get("iday", c.dayPasses);
  f.get("spacex", c.spacex);
  c.scope.minAlt = f.number("smin", 10, 75, c.scope.minAlt);
  c.scope.until = f.number("suntil", 9, 18, c.scope.until);
  c.scope.kinds = f.number("skinds", 0, 255, c.scope.kinds) & ALL_KINDS;
  if (!c.scope.kinds) c.scope.kinds = ALL_KINDS;

  if (Alarm a; f.getStruct("alarm", a) && a.hour < 24 && a.minute < 60 && a.repeat < REPEATS &&
               a.style < ALARM_STYLES && a.message <= ALARM_MSGS && a.minutes >= 1 && a.minutes <= 30)
    c.alarm = a;
  f.get("amsg", c.ownMsg);
  uint32_t until = 0;
  f.get("quntil", until);
  c.quiet.until = until;
  f.get("qoff", c.quiet.off);
  f.get("qnight", c.quiet.nightly);
  c.quiet.from = f.number("qfrom", 0, 255, c.quiet.from) % 24;
  c.quiet.to = f.number("qto", 0, 255, c.quiet.to) % 24;
  return c.ssid[0];
}

void saveConfig(const Config &c) {
  Writer f;
  f.set("ssid", c.ssid);
  f.set("pass", c.pass);

  f.set("place", c.place);
  f.set("label", c.label);
  f.set("tz", c.tz);
  if (c.located) {
    f.set("lat", c.lat);
    f.set("lon", c.lon);
  } else {
    f.erase("lat");
    f.erase("lon");
  }
  f.set("metric", c.metric);
  f.set("h24", c.h24);

  f.set("theme", c.theme);
  f.set("bright", c.brightness);
  f.set("cbg", c.customBg);
  f.set("ctx", c.customText);
  f.set("turn", c.turn);
  f.set("rauto", c.autoRotate);

  f.set("sky2", c.pageMask);
  f.set("home", c.home);
  f.set("auto", c.cycle);
  f.set("autos2", c.cycleSeconds);

  f.set("galt", (uint8_t)c.limits.minAlt);
  f.set("gmag", (uint8_t)lroundf(c.limits.maxMag * 10 + 100));
  f.set("gdur", (uint8_t)(c.limits.minSec / 10));
  f.set("lead", (uint8_t)c.alerts.lead);
  f.set("beep", c.alerts.sound);
  f.set("agood", c.alerts.autoGood);
  f.set("iday", c.dayPasses);
  f.set("spacex", c.spacex);
  f.set("smin", (uint8_t)c.scope.minAlt);
  f.set("suntil", (uint8_t)c.scope.until);
  f.set("skinds", (uint8_t)c.scope.kinds);

  f.setStruct("alarm", c.alarm);
  f.set("amsg", c.ownMsg);
  f.set("qoff", c.quiet.off);
  f.set("qnight", c.quiet.nightly);
  f.set("qfrom", c.quiet.from);
  f.set("qto", c.quiet.to);
}

void saveTurn(uint8_t turn) { Writer().set("turn", turn); }
void saveRotations(uint8_t map) { Writer().set("rmap", map); }
void saveLook(uint8_t look) { Writer().set("look", look); }
void saveTimeZone(const char *tz) { Writer().set("tz", tz); }
void saveAlarm(const Alarm &a) { Writer().setStruct("alarm", a); }
void savePicks(const Picks &k) { Writer().setStruct("picks", k); }

void savePlace(const Place &p) {
  Writer f;
  f.set("lat", p.lat);
  f.set("lon", p.lon);
  f.set("label", p.label);
  f.set("tz", p.tz);
}

void saveQuiet(const Quiet &q) {
  Writer f;
  f.set("quntil", (uint32_t)q.until);
  f.set("qnight", q.nightly);
  f.set("qfrom", q.from);
  f.set("qto", q.to);
}

void saveOrbit(const char *l1, const char *l2) {
  Writer f;
  f.set("tle1", l1);
  f.set("tle2", l2);
}

bool loadOrbit(char l1[80], char l2[80]) {
  Reader f;
  char a[80] = "", b[80] = "";
  f.get("tle1", a);
  f.get("tle2", b);
  strcpy(l1, a);
  strcpy(l2, b);
  return a[0] == '1';
}

bool settingsExist() { return (bool)Reader(); }
void askForSetup() { Writer().set("setup", true); }
void askForHello(bool on) { Writer().set("hello", on); }

bool helloAsked() {
  bool on = false;
  Reader().get("hello", on);
  return on;
}

bool setupAsked() {
  Writer f;
  bool on = false;
  if (f.get("setup", on)) f.erase("setup");
  return on;
}
