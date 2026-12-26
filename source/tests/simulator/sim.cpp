// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
// A pretend clock: time, tasks, flash, hardware and internet, all made up and all repeatable.
#include <map>
#include <string>
#include <vector>
#include <ucontext.h>
#include "simcore.h"
#include "draw.h"
#include "ui.h"
#include "board.h"
#include "settings.h"
#include "fetch.h"
#include "wifi.h"
#include "web.h"
#include "rules.h"
#include "sounds.h"
#undef gettimeofday
static double START = 1798157760;
static bool haveTime = true;
static int64_t us = 1000;  // since power on

static double unixT() { return (haveTime ? START : 100) + us / 1e6; }

int64_t esp_timer_get_time() { return us; }

int simClock(timeval *t, void *) {
  double x = unixT();
  t->tv_sec = (time_t)x;
  t->tv_usec = (x - t->tv_sec) * 1e6;
  return 0;
}

// tasks
struct Task {
  ucontext_t c;
  int64_t wake = 0;
  std::vector<char> stack;
  void (*f)(void *);
};

static std::vector<Task *> tasks;
static Task *cur;
static ucontext_t back;

static void sleepUntil(int64_t t) {
  cur->wake = t;
  swapcontext(&cur->c, &back);
}

static bool fast = false;  // skip ahead during long waits

void vTaskDelay(uint32_t ms) {
  if (fast && ms == 15) ms = 500;
  if (fast && ms == 1000) ms = 5000;
  sleepUntil(us + (ms ? ms : 1) * 1000LL);
}

struct Mx {
  bool held = false;
};

SemaphoreHandle_t xSemaphoreCreateMutex() { return new Mx; }

int xSemaphoreTake(SemaphoreHandle_t h, uint32_t w) {
  Mx *m = (Mx *)h;
  int64_t end = us + w * 1000LL;
  while (m->held) {
    if (w != portMAX_DELAY && us >= end) return 0;
    sleepUntil(us + 1000);
  }
  m->held = true;
  return 1;
}

int xSemaphoreGive(SemaphoreHandle_t h) {
  ((Mx *)h)->held = false;
  return 1;
}

static void entry() {
  cur->f(nullptr);
  cur->wake = INT64_MAX;
  swapcontext(&cur->c, &back);
}

static void addTask(void (*f)(void *)) {
  Task *t = new Task;
  t->f = f;
  t->stack.resize(1 << 20);
  getcontext(&t->c);
  t->c.uc_stack.ss_sp = t->stack.data();
  t->c.uc_stack.ss_size = t->stack.size();
  t->c.uc_link = &back;
  t->wake = us;
  makecontext(&t->c, entry, 0);
  tasks.push_back(t);
}

int xTaskCreatePinnedToCore(void (*f)(void *), const char *, int, void *, int, TaskHandle_t *, int) {
  addTask(f);
  return 1;
}

// the diary
static void note(const char *fmt, ...) {
  va_list a;
  va_start(a, fmt);
  printf("%9.2f ", us / 1e6);
  vprintf(fmt, a);
  puts("");
  va_end(a);
}

static bool stopped = false;
static int restarts = 0;

[[noreturn]] void esp_restart() {
  note("restart");
  stopped = true;
  for (;;) sleepUntil(INT64_MAX);
}

// flash
static std::map<std::string, std::string> flash;
static bool made = false;

int nvs_flash_erase() {
  flash.clear();
  note("flash erased");
  return 0;
}

int nvs_open(const char *, int w, nvs_handle_t *h) {
  *h = w;
  if (w) made = true;
  return !made;
}

static bool quietFlash = false;

static void wrote(const char *k, const std::string &v) {
  auto i = flash.find(k);
  if (i == flash.end() || i->second != v) {
    if (!quietFlash) {
      std::string s;
      for (unsigned char c : v) {
        char b[4];
        sprintf(b, "%02x", c);
        s += b;
      }
      if (strcmp(k, "picks")) note("saved %s=%s", k, s.c_str());
    }
    flash[k] = v;
  }
}

int nvs_erase_key(nvs_handle_t, const char *k) {
  if (flash.erase(k)) note("erased %s", k);
  return 0;
}

#define N(T, S)                                                      \
  int nvs_get_##S(nvs_handle_t, const char *k, T *v) {               \
    auto i = flash.find(k);                                          \
    if (i == flash.end() || i->second.size() != sizeof(T)) return 1; \
    memcpy(v, i->second.data(), sizeof(T));                          \
    return 0;                                                        \
  }                                                                  \
  int nvs_set_##S(nvs_handle_t, const char *k, T v) {                \
    wrote(k, std::string((char *)&v, sizeof v));                     \
    return 0;                                                        \
  }

N(uint8_t, u8)
N(uint16_t, u16) N(uint32_t, u32) int nvs_get_blob(nvs_handle_t, const char *k, void *o, size_t *n) {
  auto i = flash.find(k);
  if (i == flash.end() || i->second.size() > *n) return 1;
  *n = i->second.size();
  memcpy(o, i->second.data(), *n);
  return 0;
}

int nvs_set_blob(nvs_handle_t, const char *k, const void *o, size_t n) {
  wrote(k, std::string((char *)o, n));
  return 0;
}

int nvs_get_str(nvs_handle_t h, const char *k, char *o, size_t *n) { return nvs_get_blob(h, k, o, n); }

int nvs_set_str(nvs_handle_t h, const char *k, const char *s) { return nvs_set_blob(h, k, s, strlen(s) + 1); }

// hardware
static int light = -1, turnNow = 0, lookNow = 2;
static bool touchDown, btn[8], charging;
static int tx, ty;
static float gx = 0, gy = 1, gz = 0;
static uint64_t shown;
static std::string screen;

void boardInit() {}

void boardTurn(int n) {
  if (n != turnNow) note("turn %d", n);
  turnNow = n;
}

void boardLight(int p) {
  if (p != light) note("light %d", p);
  light = p;
}

void boardLook(int n) {
  if (n != lookNow) note("look %d", n);
  lookNow = n;
}

void boardPush(const uint16_t *f) {
  static uint16_t c[W * W];
  memcpy(c, f, sizeof c);
  uint64_t h = 1469598103934665603ull;
  for (int i = 0; i < W * W; i++) h = (h ^ c[i]) * 1099511628211ull;
  shown = h;
}

bool boardTouch(int &x, int &y) {
  if (touchDown) x = tx, y = ty;
  return touchDown;
}

bool boardBtn(int b) { return btn[b]; }

bool boardCharging() { return charging; }

bool boardHasTilt() { return true; }

static int tiltResets = 0;

void boardTiltRestart() { note("tilt restart"); }

bool boardTilt(float &x, float &y, float &z) {
  x = gx, y = gy, z = gz;
  return gz < 5;
}

void boardOff() { note("off"); }

void boardAlarm(int s) { note("alarm %d", s); }

// internet and phone
static bool online = true, wxOk = true, phoneSaved = false;
static int phonePlay = -1, wxCloud = 10;
static bool mustRestart = false;
static int fetches[6];

static void fillWeather(Weather &w, bool metric) {
  memset((void *)&w, 0, sizeof w);
  w.ok = true;
  w.at = unixT();
  w.temp = metric ? 5 : 41;
  w.code = 2;
  w.cloud = wxCloud;
  strcpy(w.tz, "CST6CDT,M3.2.0,M11.1.0");
  for (int i = 0; i < 168; i++) {
    w.hours[w.hourCount++] = {(uint32_t)(unixT() - 36000 + i * 3600), 30, (uint8_t)wxCloud, 2, true};
  }
}

static bool orbit(char *a, char *b) {
  note("fetch orbit");
  vTaskDelay(900);
  if (!online) return false;
  strcpy(a, "1 25544U 98067A   26357.96178094  .00000000  00000-0  93700-4 0  9990");
  strcpy(b, "2 25544  51.6320  80.8060 0006320  39.0471 320.9615 15.49970662    12");
  return true;
}

static bool rockets(bool sx, Launches &l) {
  note("fetch launches %d", sx);
  vTaskDelay(700);
  if (!wxOk) return false;
  memset((void *)&l, 0, sizeof l);
  static char j[600];
  sprintf(
      j,
      "{\"results\":[{\"name\":\"F | A\",\"net\":\"2026-12-25T13:00:00Z\",\"net_precision\":{\"id\":1},\"status\":{\"id\":1},\"launch_service_provider\":{\"name\":\"SpaceX\"}}]}");
  LaunchReader r(sx);
  r.feed(j, strlen(j));
  return r.finish(l, unixT());
}

static bool stats(Score &s) {
  note("fetch score");
  vTaskDelay(600);
  if (!wxOk) return false;
  char j[300];
  sprintf(
      j,
      "{\"year\":2026,\"total\":300,\"outcomes\":{\"success\":290},\"by_provider\":[{\"name\":\"SpaceX\",\"count\":160}]}");
  return parseScore(j, unixT(), s);
}

static bool weather(bool m, Weather &w) {
  note("fetch weather %d", m);
  vTaskDelay(800);
  if (!wxOk) return false;
  fillWeather(w, m);
  return true;
}

static int place(const char *t, Place &p) {
  note("fetch place %s", t);
  vTaskDelay(500);
  if (!strcmp(t, "Nowhere")) return 0;
  if (!online) return -1;
  p.lat = 41.8781, p.lon = -87.6298;
  strcpy(p.label, "Chicago, Illinois");
  strcpy(p.tz, "CST6CDT,M3.2.0,M11.1.0");
  return 1;
}

static void play(int s) { note("sound %d", s); }

void boardPlay(int s) { play(s); }

int boardBatt() { return 77; }

bool fetchWeather(double, double, bool m, Weather &w) { return weather(m, w); }

bool fetchLaunches(bool s, Launches &l) { return rockets(s, l); }

bool fetchScore(Score &s) { return stats(s); }

bool fetchOrbit(char *a, char *b) { return orbit(a, b); }

Lookup fetchPlace(const char *t, Place &p) {
  int r = place(t, p);
  return r == 1 ? Lookup::FOUND : r ? Lookup::NO_ANSWER : Lookup::NOT_FOUND;
}

void wifiInit() {}

void wifiJoin(const char *, const char *) { note("join"); }

bool wifiUp() { return online && us > 3000000; }

void wifiAddress(char *o) { strcpy(o, "192.168.86.74"); }

void wifiSetup(char *p) {
  note("setup network");
  strcpy(p, "48213907");
}

void webStart(bool) {}

bool restartAsked() { return mustRestart; }

bool settingsChanged() {
  bool c = phoneSaved;
  phoneSaved = false;
  return c;
}

bool turnAsked() {
  bool t = phonePlay == 90;
  if (t) phonePlay = -1;
  return t;
}

int soundAsked() {
  int p = phonePlay;
  if (p == 90) return -1;
  phonePlay = -1;
  return p < 0 ? -1 : p >= 50 ? p - 50 : alertSound(p, false);
}

extern "C" void app_main();
// the person
static void person(void *);

static void wait(double s) {
  fast = s > 1000;
  int64_t end = us + (int64_t)(s * 1e6);
  if (fast) {
    sleepUntil(end - 20000000);
    fast = false;
  }
  sleepUntil(end);
}

static void tap(int x, int y, double hold = .1) {
  tx = x, ty = y;
  touchDown = true;
  wait(hold);
  touchDown = false;
  wait(.4);
}

static void swipe(int a, int b) {
  ty = 120;
  touchDown = true;
  for (int i = 0; i <= 5; i++) {
    tx = a + (b - a) * i / 5;
    wait(.03);
  }
  touchDown = false;
  wait(.4);
}

static void press(int b, double hold = .1) {
  btn[b] = true;
  wait(hold);
  btn[b] = false;
  wait(.4);
}

static void look(const char *what) {
  int64_t s = us - (int64_t)0;
  double f = unixT();
  wait(ceil(f) - f + .5);
  note("screen %s %016llx", what, (unsigned long long)shown);
  (void)s;
}

static void put8(const char *k, uint8_t v) {
  quietFlash = true;
  nvs_set_u8(1, k, v);
  quietFlash = false;
}

static void puts_(const char *k, const char *v) {
  quietFlash = true;
  nvs_set_str(1, k, v);
  quietFlash = false;
}

static void put16(const char *k, uint16_t v) {
  quietFlash = true;
  nvs_set_u16(1, k, v);
  quietFlash = false;
}

static void phone() {
  phoneSaved = true;
  wait(.5);
}

static void setAlarm(int h, int m, int rep, int style, int mins) {
  Alarm a;
  memset(&a, 0, sizeof a);
  uint8_t b[7] = {1, (uint8_t)h, (uint8_t)m, (uint8_t)rep, (uint8_t)style, (uint8_t)mins, 1};
  memcpy(&a, b, 7);
  quietFlash = true;
  nvs_set_blob(1, "alarm", &a, sizeof a);
  quietFlash = false;
}

static const char *scene;

static void home() {
  made = true;
  puts_("ssid", "wifi");
  puts_("lat", "41.87810");
  puts_("lon", "-87.62980");
  puts_("label", "Chicago, Illinois");
  puts_("tz", "CST6CDT,M3.2.0,M11.1.0");
}

static void person(void *) {
  std::string s = scene;
  wait(5);
  look("start");
  wait(20);
  look("ready");
  if (s == "pages") {
    for (int i = 0; i < 14; i++) {
      tap(200, 120);
      look("right");
    }
    for (int i = 0; i < 14; i++) {
      swipe(60, 200);
      look("back");
    }
    for (int i = 0; i < 6; i++) {
      press(BTN_PLUS);
      look("plus");
    }
    tap(120, 100);
    look("list");
    tap(120, 100);
    tap(200, 100);
    look("list3");
    tap(30, 10);
    look("next");
    for (int i = 0; i < 4; i++) {
      press(BTN_BOOT);
      look("boot");
    }
    wait(95);
    look("gone home");
    press(BTN_PWR);
    look("dim");
    press(BTN_PWR);
    look("red");
    press(BTN_PWR);
    look("normal");
    press(BTN_PLUS, 2);
    look("tuning");
    press(BTN_PLUS, 2);
    press(BTN_PLUS, 2);
    wait(10);
    look("tuned");
    swipe(100, 80);
    look("short swipe");
    press(BTN_PLUS, .01);
    look("too short");
  } else if (s == "quiet") {
    tap(200, 20);
    look("bell");
    wait(6);
    tap(200, 20);
    look("bell again");
    for (int i = 0; i < 3; i++) press(BTN_BOOT);
    look("quiet page?");
    tap(120, 120);
    look("quiet");
    tap(20, 120);
    look("loud");
    swipe(200, 140);
    look("not enough");
    swipe(200, 100);
    look("swiped");
    put8("qnight", 1);
    put8("qfrom", 18);
    put8("qto", 7);
    phone();
    look("nightly");
    press(BTN_PLUS);
    tap(120, 120);
    look("leave it");
    wait(40);
    look("dark");
    wait(6 * 3600);
    look("later");
    tap(200, 20);
    wait(8 * 3600);
    look("morning");
  } else if (s == "alerts") {
    for (int i = 0; i < 9; i++) {
      wait(10 * 3600);
      look("hours");
    }  // through the flyover on Dec 27 at 6:40
  } else if (s == "flyover") {
    double pass = 1798375171 - 380;
    wait(pass - unixT());
    look("before");
    for (int i = 0; i < 90; i++) {
      wait(9);
      look("map");
      if (i == 60) tap(120, 120);
    }
    for (int i = 0; i < 3; i++) {
      wait(8 * 3600);
      look("next");
    }
  } else if (s == "cloudy" || s == "allcloud") {
    wxCloud = 95;
    wait(1798375171 - 900 - unixT());
    look("cloudy");
    for (int i = 0; i < 30; i++) {
      wait(30);
      look("map");
    }
  } else if (s == "alarm") {
    setAlarm(18, 20, 3, 5, 2);
    phone();
    look("set");
    wait(1798158000 - unixT() + 3);
    look("rings");
    wait(1);
    look("flash");
    wait(130);
    look("stopped itself");
    wait(60);
    setAlarm(18, 25, 0, 2, 5);
    phone();
    wait(1798158300 - unixT() + 5);
    look("rings2");
    tap(120, 120);
    look("silenced");
    tap(200, 120);
    look("tap works");
    wait(86400);
    look("tomorrow");
    press(BTN_PWR);
    look("silenced by button");
    wait(5);
    press(BTN_PWR);
    look("then dims");
    setAlarm(18, 28, 0, 1, 1);
    phone();
    tx = 60;
    ty = 60;
    wait(1798158480 + 86400 - unixT() - 1);
    touchDown = true;
    wait(4);
    look("held through");
    touchDown = false;
    wait(1);
    look("still rings");
    wait(70);
    look("over");
  } else if (s == "cycle") {
    put8("auto", 1);
    put16("autos2", 7);
    put16("sky2", 0x3FF);
    phone();
    for (int i = 0; i < 40; i++) {
      wait(3);
      look("cycling");
    }
    tap(200, 120);
    for (int i = 0; i < 20; i++) {
      wait(2);
      look("after touch");
    }
    put16("sky2", 0x05);
    put8("home", 2);
    phone();
    for (int i = 0; i < 20; i++) {
      wait(2);
      look("two pages");
    }
    put8("auto", 0);
    phone();
    press(BTN_PLUS);
    look("moved");
    wait(95);
    look("home 2");
  } else if (s == "tilt") {
    put8("rauto", 1);
    phone();
    float d[][3] = {{1, 0, 0}, {0, -1, 0}, {-1, 0, 0},   {0, 1, 0}, {.6, .6, .5},
                    {0, 0, 1}, {1, 0, 0},  {.1, .1, .1}, {9, 9, 9}};
    for (auto &g : d) {
      gx = g[0], gy = g[1], gz = g[2];
      wait(.4);
      look("tilting");
      wait(2);
      look("tilted");
    }
    wait(30);
    gx = 0, gy = -1, gz = 0;
    wait(3);
    look("back");
    phonePlay = 90;
    wait(1);
    look("taught");
    gx = 1, gy = 0;
    wait(3);
    gx = 0, gy = -1;
    wait(3);
    look("remembered");
    put8("rauto", 0);
    phone();
    phonePlay = 90;
    wait(1);
    look("by hand");
    phonePlay = 3;
    wait(1);
    phonePlay = 57;
    wait(1);
  } else if (s == "offline") {
    online = wxOk = false;
    look("offline");
    for (int i = 0; i < 13; i++) {
      press(BTN_PLUS);
      look("offline page");
    }
    for (int i = 0; i < 12; i++) {
      wait(1800);
      look("offline later");
    }
    online = wxOk = true;
    wait(3700);
    look("back");
    online = wxOk = false;
    for (int i = 0; i < 40; i++) {
      START += 10 * 3600;
      wait(30);
      look("days");
      for (int k = 0; k < 13; k++) {
        press(BTN_PLUS);
        look("days page");
      }
    }
  } else if (s == "phone") {
    put8("metric", 1);
    phone();
    wait(3);
    look("metric");
    put8("h24", 1);
    phone();
    look("h24");
    put8("theme", 2);
    phone();
    look("theme");
    put8("spacex", 1);
    phone();
    wait(3);
    put8("iday", 1);
    phone();
    wait(60);
    tap(200, 120);
    tap(200, 120);
    look("day passes");
    put8("galt", 80);
    phone();
    wait(4);
    look("strict");
    put8("galt", 40);
    put8("bright", 30);
    put8("look", 1);
    phone();
    look("more");
    put8("smin", 60);
    phone();
    wait(8);
    for (int i = 0; i < 13; i++) {
      press(BTN_PLUS);
      look("page");
    }
    put16("sky2", 1);
    phone();
    look("one page");
    press(BTN_PLUS);
    look("one page");
    charging = true;
    look("charging");
    mustRestart = true;
    wait(3);
  } else if (s == "setup") {
    press(BTN_BOOT, 6);
    wait(3);
  } else if (s == "off") {
    press(BTN_PWR, 3);
    wait(3);
  } else if (s == "first") {
    mustRestart = true;
    wait(4);
    mustRestart = false;
  } else if (s == "again") {
    tap(100, 100);
    wait(3);
  } else if (s == "hello") {
    look("hello");
    wait(30);
    look("hello");
    tap(200, 120);
    look("touched");
    wait(12);
    look("clock");
    wait(100);
    look("clock");
    wait(1);
  } else if (s == "helloleft") {
    wait(700);
    look("gave up");
  } else if (s == "lost") {
    wait(60);
    look("lost");
  }
  note("end");
  stopped = true;
  sleepUntil(INT64_MAX);
}

int main(int, char **v) {
  scene = v[1];
  std::string s = scene;
  if (s != "first") home();
  if (s == "again") put8("setup", 1);
  if (s == "hello" || s == "helloleft") {
    put8("hello", 1);
    quietFlash = true;
    nvs_erase_key(1, "lat");
    nvs_erase_key(1, "tz");
    quietFlash = false;
    puts_("place", "Chicago, IL");
  }
  if (s == "lost") {
    nvs_erase_key(1, "lat");
    nvs_erase_key(1, "tz");
    puts_("place", "Nowhere");
  }
  if (s == "allcloud") {
    Picks p;
    memset((void *)&p, 0, sizeof p);
    pickSet(p, 1798375370, true, START);
    quietFlash = true;
    nvs_set_blob(1, "picks", &p, sizeof p);
    quietFlash = false;
  }
  addTask([](void *) {
    app_main();
    note("app ended");
  });
  addTask(person);
  while (!stopped) {
    Task *n = tasks[0];
    for (Task *t : tasks)
      if (t->wake < n->wake) n = t;
    if (n->wake == INT64_MAX) break;
    if (n->wake > us) us = n->wake;
    cur = n;
    swapcontext(&back, &n->c);
  }
}
