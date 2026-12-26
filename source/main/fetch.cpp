// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "fetch.h"
#include <algorithm>
#include <memory>
#include <new>
#include <stdio.h>
#include <string.h>
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "json.h"

static const char *TAG = "fetch";

#ifdef QEMU_TEST
#define URL_LAUNCHES "http://10.0.2.2:8099/launches"
#define URL_LAUNCHES_BACKUP "http://10.0.2.2:8099/ol"
#define URL_SCORE "http://10.0.2.2:8099/stats"
#else
#define URL_LAUNCHES \
  "https://ll.thespacedevs.com/2.3.0/launches/upcoming/?format=json&mode=normal&limit=6&hide_recent_previous=true"
#define URL_LAUNCHES_BACKUP "https://openliftoff.com/v1/upcoming.json"  // a separate copy of the same data
#define URL_SCORE "https://openliftoff.com/v1/stats.json"
#endif
#define URL_ORBIT "https://celestrak.org/NORAD/elements/gp.php?CATNR=25544&FORMAT=TLE"
#define URL_ORBIT_BACKUP "https://api.wheretheiss.at/v1/satellites/25544/tles"

namespace {
// One download, read piece by piece
class Download {
 public:
  explicit Download(const char *url) : url(url), started(esp_timer_get_time()) {
    esp_http_client_config_t c = {};
    c.url = url;
    c.timeout_ms = 15000;
    c.crt_bundle_attach = esp_crt_bundle_attach;
    c.user_agent = "NightSkyClock/1.0 (ESP32-S3)";
    c.buffer_size = 2048;
    client = esp_http_client_init(&c);
    if (!client || esp_http_client_open(client, 0) != ESP_OK) return;
    esp_http_client_fetch_headers(client);
    status = esp_http_client_get_status_code(client);
    if (status != 200) ESP_LOGW(TAG, "%s -> %d", url, status);
  }
  ~Download() {
    if (!client) return;
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
  }
  Download(const Download &) = delete;
  Download &operator=(const Download &) = delete;

  bool ok() const { return status == 200; }
  bool tooSlow() const { return esp_timer_get_time() - started >= LONGEST_US; }
  int read(char *out, int cap) {  // 0 or less when there is no more, or it has taken too long
    return ok() && !tooSlow() ? esp_http_client_read(client, out, std::min(cap, PIECE)) : 0;
  }

  static constexpr int PIECE = 32;  // small, because a read waits until its piece is full
 private:
  static constexpr int64_t LONGEST_US = 45'000'000;  // however slowly the other end talks
  const char *const url;
  const int64_t started;
  esp_http_client_handle_t client = nullptr;
  int status = 0;
};

struct HeapFree {
  void operator()(char *p) const { heap_caps_free(p); }
};
using Buffer = std::unique_ptr<char[], HeapFree>;

Buffer bigBuffer(size_t n) {  // in the large, slow memory if there is any
  return Buffer((char *)heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT));
}
}  // namespace

int fetchText(const char *url, char *out, int cap) {
  Download d(url);
  if (!d.ok()) return -1;
  int n = 0, r;
  while (n < cap - 1 && (r = d.read(out + n, cap - 1 - n)) > 0) n += r;
  out[n] = 0;
  if (!d.tooSlow()) return n;
  ESP_LOGW(TAG, "too slow, gave up");
  return -1;
}

// ---- rocket launches: read as they arrive, so the size of the reply does not matter
static bool launchesFrom(const char *url, bool spacexOnly, Launches &out) {
  constexpr long MOST = 1000000;
  std::unique_ptr<LaunchReader> reader(new (std::nothrow) LaunchReader(spacexOnly));
  if (!reader) return false;
  Download d(url);
  char piece[Download::PIECE];
  long total = 0;
  for (int r; !reader->enough() && total < MOST && (r = d.read(piece, sizeof piece)) > 0; total += r)
    reader->feed(piece, r);
  const bool ok = d.ok() && reader->finish(out, time(nullptr));
  ESP_LOGI(TAG, "launches: %ld bytes, %s", total, ok ? "ok" : "failed");
  return ok;
}

bool fetchLaunches(bool spacexOnly, Launches &out) {
  return launchesFrom(spacexOnly ? URL_LAUNCHES "&lsp__id=121" : URL_LAUNCHES, spacexOnly, out) ||
         launchesFrom(URL_LAUNCHES_BACKUP, spacexOnly, out);
}

bool fetchScore(Score &out) {
  constexpr int CAP = 40000;
  Buffer b = bigBuffer(CAP);
  return b && fetchText(URL_SCORE, b.get(), CAP) > 0 && parseScore(b.get(), time(nullptr), out);
}

// ---- places
Lookup fetchPlace(const char *text, Place &out) {
  constexpr int CAP = 60000;
  Buffer b = bigBuffer(CAP);
  if (!b) return Lookup::NO_ANSWER;
  for (bool splitAtSpace : {false, true}) {
    PlaceQuery q;
    if (!geoQuery(text, splitAtSpace, q)) continue;
    if (fetchText(q.url, b.get(), CAP) <= 0) return Lookup::NO_ANSWER;
    if (geoPick(b.get(), q.filter, out)) return Lookup::FOUND;
  }
  return Lookup::NOT_FOUND;
}

// ---- weather
bool fetchWeather(double lat, double lon, bool metric, Weather &out) {
  constexpr int CAP = 40000;
  Buffer b = bigBuffer(CAP);
  char url[640];
  snprintf(url, sizeof url,
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,apparent_temperature,relative_humidity_2m,is_day,weather_code,cloud_cover,"
           "wind_speed_10m&hourly=temperature_2m,cloud_cover,weather_code,is_day"
           "&daily=temperature_2m_max,temperature_2m_min&temperature_unit=%s&wind_speed_unit=%s"
           "&timeformat=unixtime&timezone=auto&forecast_days=7",
           lat, lon, metric ? "celsius" : "fahrenheit", metric ? "kmh" : "mph");
  return b && fetchText(url, b.get(), CAP) > 0 && parseWeather(b.get(), out);
}

bool parseWeather(const char *json, Weather &out) {
  const Json reply = jsonParse(json);
  const cJSON *now = cJSON_GetObjectItem(reply.get(), "current"), *hourly = cJSON_GetObjectItem(reply.get(), "hourly"),
              *daily = cJSON_GetObjectItem(reply.get(), "daily");
  if (!now || !hourly || !daily || !cJSON_GetObjectItem(now, "temperature_2m")) return false;
  static Weather w;
  w = {};
  w.at = jsonNumber(now, "time");
  w.temp = jsonNumber(now, "temperature_2m");
  w.feels = jsonNumber(now, "apparent_temperature");
  w.humidity = jsonNumber(now, "relative_humidity_2m");
  w.wind = jsonNumber(now, "wind_speed_10m");
  w.cloud = jsonNumber(now, "cloud_cover");
  w.code = jsonNumber(now, "weather_code");
  w.day = jsonNumber(now, "is_day") > 0;

  auto today = [&](const char *key) {
    const cJSON *v = cJSON_GetArrayItem(cJSON_GetObjectItem(daily, key), 0);
    return cJSON_IsNumber(v) ? (float)v->valuedouble : 0;
  };
  w.hi = std::max(w.temp, today("temperature_2m_max"));  // it may already be past the forecast
  w.lo = std::min(w.temp, today("temperature_2m_min"));

  // five lists side by side, read together until the shortest one ends
  const char *const KEYS[] = {"time", "temperature_2m", "cloud_cover", "weather_code", "is_day"};
  const cJSON *at[5];
  std::transform(KEYS, KEYS + 5, at, [&](const char *key) {
    const cJSON *list = cJSON_GetObjectItem(hourly, key);
    return list ? list->child : nullptr;
  });
  while (w.hourCount < (int)std::size(w.hours) && std::all_of(at, at + 5, [](const cJSON *i) { return i; })) {
    w.hours[w.hourCount++] = {(uint32_t)at[0]->valuedouble, (float)at[1]->valuedouble, (uint8_t)at[2]->valuedouble,
                              (uint8_t)at[3]->valuedouble, at[4]->valuedouble > 0};
    for (const cJSON *&i : at) i = i->next;
  }
  const char *zone = tzPosix(jsonText(reply.get(), "timezone"));
  snprintf(w.tz, sizeof w.tz, "%s", zone ? zone : "");
  w.ok = true;
  out = w;
  return true;
}

// ---- the space station's orbit: two lines of 69 letters, somewhere in the reply
static bool orbitFrom(const char *url, char l1[80], char l2[80]) {
  static char b[2048];
  if (fetchText(url, b, sizeof b) <= 0) return false;
  auto copy = [](const char *from, char *to) {
    if (!from || strlen(from) < 69) return false;
    memcpy(to, from, 69);
    to[69] = 0;
    return true;
  };
  return copy(strstr(b, "1 25544"), l1) && copy(strstr(b, "2 25544"), l2);
}

bool fetchOrbit(char l1[80], char l2[80]) {
  return orbitFrom(URL_ORBIT, l1, l2) || orbitFrom(URL_ORBIT_BACKUP, l1, l2);
}
