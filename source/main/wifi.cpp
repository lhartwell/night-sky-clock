// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "wifi.h"
#include <algorithm>
#include <memory>
#include <string.h>
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

static volatile bool up, joining;
static std::unique_ptr<wifi_ap_record_t[]> found;
static uint16_t foundCount;

static void onEvent(void *, esp_event_base_t base, int32_t id, void *) {
  if (base == IP_EVENT) {
    up = true;
  } else if (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED) {
    up = false;
    if (joining) esp_wifi_connect();
  }
}

void wifiInit() {
  esp_netif_init();
  esp_event_loop_create_default();
  wifi_init_config_t w = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&w));
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onEvent, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onEvent, nullptr);
}

void wifiJoin(const char *ssid, const char *pass) {
  esp_netif_create_default_wifi_sta();
  wifi_config_t w = {};
  memcpy(w.sta.ssid, ssid, strnlen(ssid, sizeof w.sta.ssid));
  memcpy(w.sta.password, pass, strnlen(pass, sizeof w.sta.password));
  w.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;  // in a house with several access points, use the strongest
  w.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
  w.sta.pmf_cfg.capable = true;
  w.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
  joining = true;
  esp_wifi_set_mode(WIFI_MODE_STA);
  esp_wifi_set_config(WIFI_IF_STA, &w);
  esp_wifi_start();
  esp_sntp_config_t s = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
      3, ESP_SNTP_SERVER_LIST("pool.ntp.org", "time.cloudflare.com", "time.google.com"));
  esp_netif_sntp_init(&s);
}

bool wifiUp() { return up; }

void wifiAddress(char out[16]) {
  esp_netif_ip_info_t info;
  esp_netif_t *n = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (n && !esp_netif_get_ip_info(n, &info) && info.ip.addr)
    esp_ip4addr_ntoa(&info.ip, out, 16);
  else
    strcpy(out, "--");
}

// Answers every question about a name with the clock's own address, so that a phone opens the setup page by itself
static void dnsTask(void *) {
  static const uint8_t ANSWER[] = {0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 30, 0, 4, 192, 168, 4, 1};
  static uint8_t b[512 + sizeof ANSWER];
  const int s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in here = {};
  here.sin_family = AF_INET;
  here.sin_port = htons(53);
  here.sin_addr.s_addr = INADDR_ANY;
  bind(s, (sockaddr *)&here, sizeof here);
  for (;;) {
    sockaddr_in from;
    socklen_t fromSize = sizeof from;
    const int n = recvfrom(s, b, 512, 0, (sockaddr *)&from, &fromSize);
    if (n < 0) vTaskDelay(pdMS_TO_TICKS(100));
    if (n < 17 || b[5] != 1) continue;  // too short, or not exactly one question
    int end = 12;
    while (end < n && b[end]) end += b[end] + 1;  // over the name
    end += 5;                                     // and over what is asked about it
    if (end > n) continue;
    const bool wantsAddress = b[end - 3] == 1;
    b[2] = 0x81, b[3] = 0x80;  // a reply, with no error
    memset(b + 6, 0, 6);
    b[7] = wantsAddress;  // the number of answers
    if (wantsAddress) {
      memcpy(b + end, ANSWER, sizeof ANSWER);
      end += sizeof ANSWER;
    }
    sendto(s, b, end, 0, (sockaddr *)&from, fromSize);
  }
}

void wifiSetup(char pass[9]) {
  esp_netif_create_default_wifi_ap();
  esp_netif_create_default_wifi_sta();
  for (int i = 0; i < 8; i++) pass[i] = '0' + esp_random() % 10;
  pass[8] = 0;
  wifi_config_t w = {};
  strcpy((char *)w.ap.ssid, SETUP_NETWORK);
  strcpy((char *)w.ap.password, pass);
  w.ap.max_connection = 3;
  w.ap.channel = 6;
  w.ap.authmode = WIFI_AUTH_WPA2_PSK;
  esp_wifi_set_mode(WIFI_MODE_APSTA);
  esp_wifi_set_config(WIFI_IF_AP, &w);
  esp_wifi_start();
  if (!esp_wifi_scan_start(nullptr, true)) {
    esp_wifi_scan_get_ap_num(&foundCount);
    foundCount = std::min<uint16_t>(foundCount, 20);
    found = std::make_unique<wifi_ap_record_t[]>(foundCount + 1);
    esp_wifi_scan_get_ap_records(&foundCount, found.get());
  }
  xTaskCreate(dnsTask, "dns", 4096, nullptr, 4, nullptr);
}

int wifiFound() { return foundCount; }
const char *wifiFoundName(int i) { return (const char *)found[i].ssid; }
