// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
// The clock testing itself inside the emulator. Built only with -DQEMU_TEST=1; see tests/README.md.
// Lines that start with T must stay the same from version to version. Lines that start with S are about speed and
// memory.
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "draw.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_task_wdt.h"
#include "fetch.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "rules.h"
#include "settings.h"
#include "timing.h"
#include "ui.h"
#include "web.h"
#include "worker.h"

#define MOCK "http://10.0.2.2:8099"   // tests/mock_server.py, on the computer that runs the emulator
constexpr double START = 1798157760;  // Dec 24, 2026, 6:16 PM in Chicago
static const char TLE1[] = "1 25544U 98067A   26357.96178094  .00000000  00000-0  93700-4 0  9990";
static const char TLE2[] = "2 25544  51.6320  80.8060 0006320  39.0471 320.9615 15.49970662    12";
static Config cfg;

static int freeMemory() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL); }
static int lowestMemory() { return heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL); }

struct Stopwatch {
  const int64_t started = millis();
  int ms() const { return millis() - started; }
  int seconds() const { return ms() / 1000; }
};

static void startNetwork() {  // the emulator has a wired network instead of Wi-Fi
  esp_netif_init();
  esp_event_loop_create_default();
  esp_netif_config_t n = ESP_NETIF_DEFAULT_ETH();
  esp_netif_t *netif = esp_netif_new(&n);
  eth_mac_config_t mac = ETH_MAC_DEFAULT_CONFIG();
  eth_phy_config_t phy = ETH_PHY_DEFAULT_CONFIG();
  phy.autonego_timeout_ms = 100;
  esp_eth_config_t e = ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mac), esp_eth_phy_new_dp83848(&phy));
  esp_eth_handle_t eth;
  if (esp_eth_driver_install(&e, &eth)) return;
  esp_netif_attach(netif, esp_eth_new_netif_glue(eth));
  esp_eth_start(eth);
}

static void testSky(void *) {  // on a task with the same stack as the real worker
  timeval tv = {(time_t)START, 0};
  settimeofday(&tv, nullptr);
  char a[80], b[80];
  if (useOrbit(TLE1, TLE2)) saveOrbit(TLE1, TLE2);
  printf("T cache %d\n", loadOrbit(a, b) && !strcmp(TLE1, a) && !strcmp(TLE2, b));
  State &s = *shared;
  Stopwatch passes;
  findPasses(unixNow());
  printf("S passes took %d ms\n", passes.ms());
  for (int i = 0; i < s.passCount; i++)
    printf("T pass %.0f %.1f %.2f %d\n", s.passes[i].peak, s.passes[i].altPeak, s.passes[i].mag, s.passes[i].good);
  Stopwatch sky;
  findSky(START + 60);  // always the same moment, however long the search took
  printf("S sky took %d ms\n", sky.ms());
  printf("T sky dusk %.0f dawn %.0f rise %.0f set %.0f full %.0f tg %d\n", s.sky.dusk, s.sky.dawn, s.sky.moonrise,
         s.sky.moonset, s.sky.phases[2], s.sky.targetCount);

  constexpr int CAP = 14000;
  char *j = (char *)malloc(CAP);
  int n = sprintf(j,
                  "{\"current\":{\"time\":1798157700,\"temperature_2m\":41.2,\"apparent_temperature\":36.0,"
                  "\"relative_humidity_2m\":71,\"is_day\":0,\"weather_code\":2,\"cloud_cover\":38,"
                  "\"wind_speed_10m\":7.9},\"hourly\":{");
  const char *const KEYS[] = {"time", "temperature_2m", "cloud_cover", "weather_code", "is_day"};
  for (int k = 0; k < 5; k++) {
    n += sprintf(j + n, "%s\"%s\":[", k ? "," : "", KEYS[k]);
    for (int i = 0; i < 168; i++) {
      const double v[] = {1798092000. + i * 3600, 30 + i % 24 * .7, (double)(i % 100), 3,
                          i % 24 > 7 && i % 24 < 17 ? 1. : 0.};
      n += sprintf(j + n, "%s%.*f", i ? "," : "", k == 1, v[k]);
    }
    n += sprintf(j + n, "]");
  }
  sprintf(j + n, "},\"daily\":{\"temperature_2m_max\":[48.4,50],\"temperature_2m_min\":[33.1,30]}}");
  Weather &w = s.weather;
  const bool ok = parseWeather(j, w), bad = parseWeather("{oops", w);
  printf("T wx ok %d temp %.1f hi %.1f lo %.1f n %d cloud@pass %d bad-json %d\n", ok, w.temp, w.hi, w.lo, w.hourCount,
         cloudAt(w, s.passes[s.nextGood].peak), bad);
  free(j);
  printf("S worker stack left %d\n", (int)uxTaskGetStackHighWaterMark(nullptr));
  vTaskDelete(nullptr);
}

static void testScreens(State &v) {
  v = *shared;
  v.now = START;
  v.timeOk = v.wifiOk = true;
  v.battery = 70;
  v.pageMask = ALL_SKY;
  Stopwatch time;
  for (v.page = 0; v.page < P_COUNT; v.page++) {
    uiDraw(v);
    uint32_t h = 2166136261u;
    for (int i = 0; i < W * W; i++) h = (h ^ fb[i]) * 16777619u;
    printf("T page %d hash %08lx\n", v.page, (unsigned long)h);
  }
  for (int i = 0; i < 100; i++) {
    v.page = i % P_COUNT;
    uiDraw(v);
  }
  printf("S drawing took %d ms\n", time.ms());
  v.alert = v.liveOk = true;
  v.live = {40, 60, -3, true};
  v.now = v.passes[v.nextGood].start + 30;
  uiDraw(v);
  printf("S main stack left %d\n", (int)uxTaskGetStackHighWaterMark(nullptr));
}

// Someone asks for a page and walks away without reading it. How long does the next one wait?
static void testRudeVisitor(const char *page) {
  constexpr int CAP = 9000;
  char *b = (char *)malloc(CAP);
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in to = {};
  to.sin_family = AF_INET;
  to.sin_port = htons(80);
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const int connected = connect(s, (sockaddr *)&to, sizeof to);
  const int n = sprintf(b, "GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", page);
  send(s, b, n, 0);
  pause(300);
  Stopwatch wait;
  int got = -1;
  for (int tries = 0; got < 0 && tries < 12; tries++) got = fetchText("http://127.0.0.1/credits", b, CAP);
  printf("T vanish %s connect %d: next visitor got %d\nS after %d s\n", page, connected, got, wait.seconds());
  close(s);
  free(b);
  pause(500);
}

static void testLongRun(State &v) {  // hours of use in a hurry: memory must not run down
  constexpr int CAP = 16000;
  char *b = (char *)malloc(CAP);
  esp_task_wdt_add(nullptr);
  static const char *const REPLIES[] = {"good", "good", "good", "404", "cut", "junk", "empty"};
  int ok = 0, bad = 0;
  for (int r = 0; r <= ROUNDS; r++) {
    esp_task_wdt_reset();
    static Weather w;
    static Place place;
    char url[64];
    sprintf(url, MOCK "/%s", REPLIES[r % 7]);
    fetchText(url, b, CAP) > 0 && parseWeather(b, w) ? ok++ : bad++;
    geoPick(r % 2 ? b
                  : "{\"results\":[{\"name\":\"Oviedo\",\"latitude\":43.3,\"longitude\":-5.8,\"country_code\":\"ES\","
                    "\"country\":\"Spain\",\"timezone\":\"Europe/Madrid\"}]}",
            "Spain", place);
    if (r % 30 == 0) findSky(unixNow() + r * 3600);
    if (r % 300 == 0) findPasses(unixNow());
    v.alert = r % 10 == 0;
    v.page = r % P_COUNT;
    v.theme = r % THEMES;
    v.now += 977;
    uiDraw(v);
    if (r % 50 == 0) {
      saveQuiet({(double)r, true, 1, 2, false});
      saveTurn(0);
    }
    if (r % 300 == 0)
      printf("T round %d ok %d bad %d\nS free %d lowest %d\n", r, ok, bad, freeMemory(), lowestMemory());
  }
  {
    static SkyEv e[MAXEV];
    Stopwatch time;
    const int n = computeEvents(START, shared->site, e, MAXEV, [] { vTaskDelay(1); });
    printf("S events took %d ms, stack left %d\n", time.ms(), (int)uxTaskGetStackHighWaterMark(nullptr));
    for (int i = 0; i < n; i++) printf("T event %.0f %s | %s\n", e[i].t, e[i].title, e[i].detail);
    esp_task_wdt_reset();
  }
  Score score = {};
  static Launches launches;
  int scores = 0, lists = 0;
  for (int r = 0; r < 10; r++) {
    esp_task_wdt_reset();
    scores += fetchScore(score);
    lists += fetchLaunches(false, launches);
  }
  printf("T score good %d of 10: %d %d %s\n", scores, score.total, score.won, score.rows[0].name);
  printf("T launches good %d of 10, first [%s]\n", lists, launches.list[0].name);
  esp_task_wdt_delete(nullptr);
  for (const char *url :
       {MOCK "/trickle", MOCK "/hang", "http://10.0.2.2:9/closed", "https://no-such-place.invalid/"}) {
    Stopwatch time;
    printf("T bad server %s: %d", url, fetchText(url, b, CAP));
    printf("\nS after %d s\n", time.seconds());
  }
  free(b);
}

static void testSettings() {
  askForSetup();
  const bool first = setupAsked(), second = setupAsked();
  printf("T setup flag %d %d\n", first, second);
  Config c;
  loadConfig(c);
  c.cycle = true;
  c.home = P_WX;
  c.alerts.lead = 10;
  saveConfig(c);
  Picks k = {};
  pickSet(k, 1798631687, true, START);
  savePicks(k);
  loadConfig(c);
  printf("T saved auto %d %d home %d lead %d picks %d on %d\n", c.cycle, c.cycleSeconds, c.home, c.alerts.lead,
         c.alerts.picks.count, pickGet(c.alerts.picks, 1798631700));
}

static void printConfig(const Config &c) {
  printf("T live th %d bg %06x tx %06x br %d turn %d ra %d mask %d auto %d/%d home %d look %d\n", c.theme,
         (unsigned)c.customBg, (unsigned)c.customText, c.brightness, c.turn, c.autoRotate, c.pageMask, c.cycle,
         c.cycleSeconds, c.home, c.look);
  printf("T live good %d snd %d alt %.0f mag %.1f dur %d lead %d day %d scope %d %d %d spacex %d picks",
         c.alerts.autoGood, c.alerts.sound, c.limits.minAlt, c.limits.maxMag, c.limits.minSec, c.alerts.lead,
         c.dayPasses, c.scope.minAlt, c.scope.until, c.scope.kinds, c.spacex);
  for (int i = 0; i < c.alerts.picks.count; i++)
    printf(" %lu=%d", (unsigned long)c.alerts.picks.list[i].t, c.alerts.picks.list[i].on);
  printf("\nT live alarm %d %02d:%02d r%d s%d m%d t%d [%s] quiet %d %d %d-%d nap %d unit %d h24 %d label [%s]\n",
         c.alarm.on, c.alarm.hour, c.alarm.minute, c.alarm.repeat, c.alarm.style, c.alarm.minutes, c.alarm.message,
         c.ownMsg, c.quiet.off, c.quiet.nightly, c.quiet.from, c.quiet.to, c.quiet.until > unixNow(), c.metric, c.h24,
         c.label);
}

static void watchThePhone() {  // tests/qemu.sh plays the phone from here on
  while (!restartAsked()) {
    pause(20);
    if (const int sound = soundAsked(); sound >= 0) printf("T play %d\n", sound);
    if (turnAsked()) printf("T turn\n");
    if (!settingsChanged()) continue;
    static Config c;
    loadConfig(c);
    if (c.dayPasses != cfg.dayPasses) {
      workerUse(c);
      takeNewConfig();
      findPasses(unixNow());
      cfg = c;
    }
    printConfig(c);
  }
  printf("S web server stack left %d\n", (int)uxTaskGetStackHighWaterMark(xTaskGetHandle("httpd")));
  Config c;
  const bool wifi = loadConfig(c);
  printf("T at the end: wifi %d located %d place [%s] label [%s] %.4f %.4f tz [%s]\n", wifi, c.located, c.place,
         c.label, c.lat, c.lon, c.tz);
}

extern "C" void app_main() {
  nvs_flash_init();
  loadConfig(cfg);
  fb = (uint16_t *)heap_caps_malloc_prefer(W * W * 2, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT);
  cfg.lat = 41.8781, cfg.lon = -87.6298;
  cfg.located = true;
  strcpy(cfg.label, "Chicago, Illinois");
  strcpy(cfg.tz, "CST6CDT,M3.2.0,M11.1.0");
  setenv("TZ", cfg.tz, 1);
  tzset();
  workerInit(cfg);
  shared->limits.minSec = 180;
  savePlace({cfg.lat, cfg.lon, "Chicago, Illinois", "CST6CDT,M3.2.0,M11.1.0"});
  startNetwork();
  webStart(false);
  xTaskCreatePinnedToCore(testSky, "worker", 24576, nullptr, 1, nullptr, 0);
  while (!shared->weather.ok) pause(100);
  static State v;
  testScreens(v);
  testRudeVisitor("/");
  testRudeVisitor("/help");
  testLongRun(v);
  saveQuiet({1798186560, true, 23, 5, false});
  testSettings();
  printf("S DONE\n");
  watchThePhone();
}
