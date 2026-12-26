// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
// Night Sky Clock for the Waveshare ESP32-S3-Touch-LCD-1.54
//
//   app.cpp      the main loop: touch, buttons, alerts, and what is on the screen
//   worker.cpp   the slow work in the background: downloads and sky math
//   web.cpp      the settings page and the manual, for a phone
//   fetch.cpp    downloads     wifi.cpp    the network
//   settings.cpp what is kept in flash     board.cpp    the hardware
//   core/        everything that needs no hardware, and can be tested on a computer
#ifndef QEMU_TEST
#include <algorithm>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "draw.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "nvs_flash.h"
#include "rules.h"
#include "settings.h"
#include "sounds.h"
#include "timetext.h"
#include "timing.h"
#include "ui.h"
#include "web.h"
#include "wifi.h"
#include "worker.h"

static const char *TAG = "app";

static void useTimeZone(const char *tz) {
  setenv("TZ", tz, 1);
  tzset();
}

static void showMessage(const char *title, const char *detail, int ms, bool red = false) {
  uiMsg(title, detail, red);
  boardPush(fb);
  pause(ms);
}

[[noreturn]] static void restart(const char *title, bool red = false) {
  showMessage(title, "Restarting...", 2000, red);
  esp_restart();
}

// A button that can be tapped or held. A press only counts after the button has been seen up
class Button {
 public:
  enum Event { NOTHING, TAPPED, HELD };
  Button(int pin, int holdMs) : pin(pin), holdMs(holdMs) {}

  Event read() {
    if (!boardBtn(pin)) {
      const bool tapped = since && millis() - since > 30;
      since = 0;
      armed = true;
      return tapped ? TAPPED : NOTHING;
    }
    if (!armed) return NOTHING;
    if (!since) since = millis();
    if (millis() - since <= holdMs) return NOTHING;
    ignore();
    return HELD;
  }
  void ignore() {  // until it has been let go
    since = 0;
    armed = false;
  }

 private:
  const int pin, holdMs;
  int64_t since = 0;
  bool armed = false;
};

class App {
 public:
  explicit App(const Config &c) : cfg(c), page(c.home) {}
  [[noreturn]] void run();

 private:
  enum Light { NORMAL, DIMMED, RED, LIGHTS };

  // each of these does one job, once every time round
  void readInput();
  void readTouch(bool down, int x, int y);
  void readButtons();
  void readTilt();
  void followClock();
  void followPhone();
  void followFlyovers();
  void ringAlarm();
  void soundAlerts();
  void checkMemory();
  void handleTap();
  void turnPages();
  void checkBattery();
  void draw();

  void applySettings();
  void stopAlarm();
  void setTurn(int turn);
  void say(int ms, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
  void touched() {
    lastUse = millis();
    redraw = true;
  }
  bool red() const { return light == RED; }
  bool ready() const { return clockIsSet() && tzOk; }
  int brightness() const;

  Config cfg;
  double now = 0;
  bool tzOk = false, redraw = true;

  // the screen
  int page, listPage = 0, listFor = -1;  // listFor: the page that listPage belongs to
  int light = NORMAL, lit = -1;          // lit: how bright the screen is now
  int64_t lastDraw = 0, lastUse = 0;
  long lastSecond = 0;
  Timer cycle;
  char toast[48] = "";
  int64_t toastUntil = 0;
  bool hello = false;  // show the address after setup
  bool helloShown = false;
  int64_t helloSince = 0;

  // touch and buttons
  struct {
    bool tap, finger;  // finger: it was the screen, not a button
    int step, x, y;    // step: which way to turn the page
  } input = {};
  bool touching = false, swallow = false;  // swallow: ignore everything until all fingers are off
  int touchX = 0, touchY = 0, lastX = 0, misses = 0, quietLoops = 0;
  Button boot{BTN_BOOT, 5000}, plus{BTN_PLUS, 1500}, power{BTN_PWR, 2000};

  // which way is up
  Tilt tilt;
  Timer tiltCheck;
  int64_t tiltOkAt = 0;
  int tiltRestarts = 0;

  // the next flyover with its alert on
  Pass alertPass = {};
  bool havePass = false, inWindow = false, alert = false, alertClosed = false;
  int alertCloud = -1, chimes = 0;  // chimes: how many of the two have sounded
  double alertFor = 0, passesFrom = 0, trackFrom = 0, trackFor = 0;
  TrackPt track[MAXTRACK];
  int trackCount = 0;

  // the alarm clock
  bool ringing = false;
  double ringEnd = 0;
  long rangAt = 0;  // the minute it last rang, so that it rings once

  int battery = -1;
  bool charging = false;
  Timer batteryCheck, memoryCheck;
  int freeKb = 0, lowMemory = 0;
};

void App::say(int ms, const char *fmt, ...) {
  va_list a;
  va_start(a, fmt);
  vsnprintf(toast, sizeof toast, fmt, a);
  va_end(a);
  toastUntil = millis() + ms;
  redraw = true;
}

// ---- touch and buttons
void App::readInput() {
  int x = 0, y = 0;
  bool down = boardTouch(x, y);
  const bool any = down || boardBtn(BTN_BOOT) || boardBtn(BTN_PLUS) || boardBtn(BTN_PWR);
  input = {};
  if (ringing && ((any && !swallow) || unixNow() >= ringEnd)) {
    stopAlarm();
    swallow = any;
  }
  if (swallow) {
    quietLoops = any ? 0 : quietLoops + 1;
    if (quietLoops > 5) {
      swallow = false;
      quietLoops = 0;
    }
  }
  if (swallow || ringing) {
    touching = false;
    for (Button *b : {&boot, &plus, &power}) b->ignore();
    return;
  }
  readTouch(down, x, y);
  readButtons();
}

void App::readTouch(bool down, int x, int y) {
  if (down) {
    if (!touching) touchX = x, touchY = y;
    touching = true;
    lastX = x;
    misses = 0;
  } else if (touching && ++misses >= 2) {  // the sensor sometimes misses a finger once
    touching = false;
    const int swipe = touchSwipe(page, touchX, lastX);
    input = {true, !swipe, swipe ? swipe : touchX > W / 2 ? 1 : -1, touchX, touchY};
  }
}

void App::readButtons() {
  switch (plus.read()) {
    case Button::TAPPED: input = {true, false, 1, 0, 0}; break;
    case Button::HELD:
      cfg.look = (cfg.look + 1) % LOOKS;
      boardLook(cfg.look);
      saveLook(cfg.look);
      page = P_CLOCK;
      say(6000, "Screen tuning %d of %d", cfg.look + 1, LOOKS);
      touched();
      break;
    default: break;
  }
  switch (boot.read()) {
    case Button::TAPPED: input = {true, false, -1, 0, 0}; break;
    case Button::HELD:
      askForSetup();
      showMessage("Set up again", "Let go of the button", 0, red());
      while (boardBtn(BTN_BOOT)) pause(20);
      pause(500);
      esp_restart();
    default: break;
  }
  switch (power.read()) {
    case Button::TAPPED:
      light = (light + 1) % LIGHTS;
      touched();
      break;
    case Button::HELD:
      showMessage("Good night", nullptr, 600, red());
      boardOff();
      esp_restart();  // only if a cable keeps the power on
    default: break;
  }
}

void App::setTurn(int turn) {
  cfg.turn = turn & 3;
  boardTurn(cfg.turn);
  saveTurn(cfg.turn);
  redraw = true;
}

void App::readTilt() {
  if (!cfg.autoRotate || touching || !tiltCheck.due()) return;
  tiltCheck.againMs(150);
  float x = 0, y = 0, z = 0;
  const int64_t ms = millis();
  if (boardTilt(x, y, z) && tiltSane(x, y, z)) {
    tiltOkAt = ms;
    tiltRestarts = 0;
    if (!tiltFeed(tilt, tiltDir(x, y, z), ms)) return;
    const int turn = cfg.rotations >> tilt.dir * 2 & 3;
    ESP_LOGI(TAG, "tilt %.2f %.2f %.2f -> side %d turn %d", x, y, z, tilt.dir, turn);
    if (turn != cfg.turn) setTurn(turn);
  } else {
    tiltFeed(tilt, -1, ms);
    if (boardHasTilt() && ms - tiltOkAt > 3000 && tiltRestarts < 6) {
      ESP_LOGW(TAG, "tilt reads %.2f %.2f %.2f", x, y, z);
      tiltRestarts++;
      boardTiltRestart();
      tiltOkAt = millis();
    }
  }
}

// ---- keeping up with the world
void App::followClock() {  // the time zone comes with the place, and again with the weather
  char tz[sizeof cfg.tz];
  {
    StateLock lock;
    strcpy(tz, shared->weather.tz);
    if (shared->placeMissing == -1) {
      shared->placeMissing = 0;
      say(12000, "%s", shared->label);
    }
  }
  if (!tz[0] || !strcmp(tz, cfg.tz)) return;
  strcpy(cfg.tz, tz);
  useTimeZone(tz);
  saveTimeZone(tz);
  tzOk = true;
  {
    StateLock lock;
    shared->tzOk = true;
  }
  workerAsk(JOB_EVENTS);
  redraw = true;
}

void App::followPhone() {
  if (settingsChanged()) applySettings();
  if (turnAsked()) {  // the phone said which way is up
    setTurn(cfg.turn + 1);
    if (cfg.autoRotate && tilt.dir >= 0) {
      cfg.rotations = tiltLearn(cfg.rotations, tilt.dir, cfg.turn, false);
      saveRotations(cfg.rotations);
    }
  }
  if (int sound = soundAsked(); sound >= 0 && !ringing) boardPlay(sound);
  if (restartAsked()) restart("Saved!", red());
}

void App::applySettings() {  // without a restart
  static Config fresh;
  loadConfig(fresh);
  uint32_t jobs = JOB_SKY | JOB_TRACK;
  if (fresh.metric != cfg.metric) jobs |= JOB_WEATHER;
  if (fresh.dayPasses != cfg.dayPasses) jobs |= JOB_PASSES;
  if (fresh.spacex != cfg.spacex || (pageOn(fresh.pageMask, P_LAUNCH) && !pageOn(cfg.pageMask, P_LAUNCH)))
    jobs |= JOB_LAUNCHES;
  if (fresh.look != cfg.look) boardLook(fresh.look);
  strcpy(fresh.tz, cfg.tz);  // followClock looks after this one
  cfg = fresh;
  boardTurn(cfg.turn);
  uiCustom(cfg.customBg, cfg.customText);
  workerUse(cfg);
  {
    StateLock lock;
    shared->limits = cfg.limits;
    shared->nextGood = markGood(shared->passes, shared->passCount, shared->limits, now);
  }
  workerAsk(jobs);
  light = NORMAL;
  tilt = Tilt();
  listPage = 0;
  rangAt = minuteKey(localTime(now));  // an alarm set for this very minute means tomorrow
  if (!pageOn(cfg.pageMask, page)) page = cfg.home;
  touched();
}

// ---- alarm clock
void App::ringAlarm() {
  if (!ready() || ringing) return;
  const struct tm m = localTime(now);
  const long minute = minuteKey(m);
  if (minute == rangAt || !alarmNow(cfg.alarm, m)) return;
  ESP_LOGI(TAG, "alarm");
  rangAt = minute;
  ringing = true;
  ringEnd = now + cfg.alarm.minutes * MINUTE;
  swallow = touching || boardBtn(BTN_BOOT) || boardBtn(BTN_PLUS) || boardBtn(BTN_PWR);  // not meant for the alarm
  touching = false;
  boardAlarm(cfg.alarm.style);
  if (cfg.alarm.repeat == R_ONCE) {
    cfg.alarm.on = false;
    saveAlarm(cfg.alarm);
  }
  touched();
}

void App::stopAlarm() {
  ESP_LOGI(TAG, "alarm stopped");
  ringing = false;
  boardAlarm(-1);
  touched();
}

// ---- flyover alerts
void App::followFlyovers() {
  Site site;
  {
    StateLock lock;
    State &s = *shared;
    s.alertPass = -1;
    for (int i = 0; i < s.passCount && s.alertPass < 0; i++)
      if (s.passes[i].end > now && passOn(cfg.alerts, s.passes[i])) s.alertPass = i;
    havePass = s.alertPass >= 0;
    if (havePass) alertPass = s.passes[s.alertPass];
    alertCloud = havePass ? cloudAt(s.weather, alertPass.peak) : -1;
    passesFrom = s.searched;
    site = s.site;
  }
  if (havePass && (passesFrom != trackFrom || fabs(alertPass.start - trackFor) > 1)) {
    const int n = stationTrack(alertPass, site, track, MAXTRACK);
    if (n >= 0) {
      trackCount = n;
      trackFrom = passesFrom;
      trackFor = alertPass.start;
      redraw = true;
    }
  }
  if (havePass && fabs(alertPass.start - alertFor) > 30 * MINUTE) {  // a different one
    alertFor = alertPass.start;
    alertClosed = false;
    chimes = 0;
  }
  inWindow = clockIsSet() && havePass && now > alertPass.start - cfg.alerts.lead * MINUTE && now < alertPass.end;
  alert = inWindow && !alertClosed;
}

void App::soundAlerts() {  // one when it is on its way, and one a minute before it starts
  if (!inWindow || ringing) return;
  const bool starting = now >= alertPass.start - MINUTE;
  if (chimes >= (starting ? 2 : 1)) return;
  chimes = starting ? 2 : 1;
  const bool cloudy = alertCloud >= 80 && pickGet(cfg.alerts.picks, alertPass.peak) != 1;  // unless it was asked for
  if (!cloudy && !quietNow(cfg.quiet, now)) boardPlay(alertSound(cfg.alerts.sound, starting));
}

// ---- pages
void App::handleTap() {
  // after setup, the address screen stays until it is touched, or for 10 minutes
  helloShown = hello && ready() && wifiUp() && !ringing && !alert;
  if (helloShown) {
    if (!helloSince) {
      helloSince = millis();
      redraw = true;
    }
    lastUse = millis();
    if (millis() - helloSince > 600000) hello = helloShown = false, redraw = true;
  }
  if (!input.tap) return;
  touched();
  if (helloShown) {
    hello = helloShown = false;
    askForHello(false);
    page = P_CLOCK;
    StateLock lock;
    say(10000, "%s", shared->label);
  } else if (alert) {
    alertClosed = true;
    alert = false;
    page = pageOn(cfg.pageMask, P_ISS) ? P_ISS : P_CLOCK;
  } else if (input.finger && listHit(page, input.y)) {
    listPage++;
  } else if (input.finger && clockIsSet() && chimeHit(page, input.x, input.y)) {
    const bool napping = now < cfg.quiet.until;
    if (napping || !quietNow(cfg.quiet, now)) {  // if it is already quiet for the night, leave it alone
      cfg.quiet.until = napping ? 0 : now + 8 * HOUR;
      saveQuiet(cfg.quiet);
    }
    if (page == P_CLOCK) {
      char b[sizeof toast];
      quietText(cfg.quiet, now, cfg.h24, b);
      say(4000, "%s", b);
    }
  } else if (!(input.finger && page == P_CHIME)) {  // there, only the button does something
    page = pageStep(page, input.step, cfg.pageMask);
  }
}

void App::turnPages() {
  if (ringing) lastUse = millis();
  if (ringing || inWindow) return;
  const int64_t idle = millis() - lastUse, turnMs = cfg.cycleSeconds * 1000LL;
  const int64_t hold = std::max<int64_t>(turnMs, 10000);  // after a touch, one full turn, and never under 10 seconds
  const bool canCycle = cfg.cycle && page < SKY_PAGES;
  if (canCycle) {
    if (idle <= hold || !cycle.due()) return;
    page = skyStep(page, 1, cfg.pageMask);
  } else {
    if (idle <= (cfg.cycle ? hold : 90000) || page == cfg.home) return;
    page = cfg.home;
  }
  cycle.againMs(turnMs);
  redraw = true;
}

// ---- looking after itself
void App::checkBattery() {
  if (batteryCheck.due()) {
    battery = boardBatt();
    batteryCheck.againMs(20000);
  }
  if (battery >= 0 && boardCharging() != charging) {
    charging = !charging;
    redraw = true;
  }
}

void App::checkMemory() {
  if (!memoryCheck.due()) return;
  memoryCheck.again(1);
  const unsigned total = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  const unsigned largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  const unsigned lowest = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
  ESP_LOGI(TAG, "memory free %u, largest %u, lowest ever %u", total, largest, lowest);
  freeKb = total / 1024;
  lowMemory = largest < 16000 ? lowMemory + 1 : 0;
  if (lowMemory >= 5 && !inWindow && !ringing) {
    ESP_LOGW(TAG, "memory low, restarting");
    esp_restart();
  }
}

int App::brightness() const {
  constexpr int DIM = 20, NIGHT = 15, NIGHT_RED = 25, ALARM = 60;
  const int hour = localTime(now).tm_hour;
  const bool night = clockIsSet() && (hour >= 22 || hour < 6) && !alert;
  int level = light == DIMMED ? DIM : red() ? NIGHT_RED : cfg.brightness;
  if (light != DIMMED && (night || quietNow(cfg.quiet, now)) && millis() - lastUse > 30000) level = NIGHT;
  if (!red()) level = std::min<int>(level, cfg.brightness);
  return ringing ? std::max(level, ALARM) : level;
}

void App::draw() {
  if ((long)now == lastSecond && !redraw && millis() - lastDraw <= 1000) return;
  lastSecond = (long)now;
  lastDraw = millis();
  redraw = false;
  if (page != listFor) {
    listFor = page;
    listPage = 0;
  }

  static State s;  // a copy, so that the worker can carry on
  {
    StateLock lock;
    s = *shared;
  }
  s.now = unixNow();
  s.timeOk = clockIsSet();
  s.wifiOk = wifiUp();
  wifiAddress(s.ip);
  s.battery = battery;
  s.charging = charging;
  s.freeKb = freeKb;
  s.uptime = millis() / 1000;

  s.quiet = cfg.quiet;
  s.alerts = cfg.alerts;
  s.alarm = cfg.alarm;
  strcpy(s.ownMsg, cfg.ownMsg);
  s.scope = cfg.scope;
  s.theme = cfg.theme;
  s.pageMask = cfg.pageMask;
  s.h24 = cfg.h24;
  s.spacex = cfg.spacex;

  s.page = page;
  s.listPage = listPage;
  s.red = red();
  s.toast = millis() < toastUntil ? toast : nullptr;
  s.hello = helloShown;
  s.ringing = ringing;
  s.ringEnd = ringEnd;
  s.alert = alert;
  std::copy(track, track + trackCount, s.alertTrack);
  s.alertTrackCount = trackCount;
  s.liveOk = s.orbitOk && inWindow && stationNow(s.now, s.site, s.live);

  uiDraw(s);
  boardPush(fb);
  if (const int level = brightness(); level != lit) boardLight(lit = level);
}

void App::run() {
  tzOk = cfg.tz[0];
  hello = helloAsked();
  lastUse = millis();
  esp_task_wdt_add(nullptr);  // if this loop ever freezes for 20 seconds, restart
  for (;; pause(15)) {
    esp_task_wdt_reset();
    now = unixNow();
    readInput();
    readTilt();
    followClock();
    followPhone();
    ringAlarm();
    followFlyovers();
    soundAlerts();
    checkMemory();
    handleTap();
    turnPages();
    checkBattery();
    draw();
  }
}

// ---- the first start, or when the person asked for it
[[noreturn]] static void runSetup(bool canCancel) {
  char pass[9];
  showMessage("Night Sky Clock", "Looking for Wi-Fi...", 0);
  boardLight(80);
  wifiSetup(pass);
  webStart(true);
  uiSetup({SETUP_NETWORK, pass, canCancel});
  boardPush(fb);
  Button power(BTN_PWR, 2000);
  const int64_t began = millis();
  while (!restartAsked()) {
    pause(50);
    int x, y;
    const int64_t shown = millis() - began;
    if (canCancel && shown > 1500 && (boardTouch(x, y) || shown > 600000)) restart("Nothing changed");
    if (power.read() == Button::HELD) boardOff();
  }
  restart("Saved!");
}

static void openFlash() {
  if (nvs_flash_init()) {  // damaged, or from a newer system
    nvs_flash_erase();
    nvs_flash_init();
  }
  if (settingsExist()) return;
  nvs_flash_deinit();  // the first run: clear what other programs left behind
  nvs_flash_erase();
  nvs_flash_init();
}

extern "C" void app_main() {
  openFlash();
  boardInit();
  static Config cfg;
  const bool haveWifi = loadConfig(cfg);
  fb = (uint16_t *)heap_caps_malloc_prefer(W * W * sizeof *fb, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT);
  if (!fb || !workerInit(cfg)) {
    ESP_LOGE(TAG, "out of memory");
    return;
  }
  useTimeZone(cfg.tz);
  uiCustom(cfg.customBg, cfg.customText);
  uiTheme(cfg.theme);
  boardTurn(cfg.turn);
  if (cfg.look != 2) boardLook(cfg.look);  // boardInit has already done that one

  wifiInit();
  if (setupAsked() || !haveWifi) runSetup(haveWifi);
  wifiJoin(cfg.ssid, cfg.pass);
  webStart(false);
  workerStart();
  static App app(cfg);
  app.run();
}
#endif
