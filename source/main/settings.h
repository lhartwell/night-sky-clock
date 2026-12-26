// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The person's choices, and the few other things kept in flash. They survive updates, so a saved name must never change
// its meaning.
#include "geo.h"
#include "model.h"

struct Config {
  // Wi-Fi
  char ssid[33] = "", pass[65] = "";
  // where the clock is
  char place[64] = "";  // as it was typed
  char label[48] = "";  // as it was found
  char tz[48] = "";
  double lat = 0, lon = 0;
  bool located = false;
  bool metric = false, h24 = false;
  // the screen
  uint8_t theme = 0, brightness = 60, look = 2;
  uint32_t customBg = 0x1E1040, customText = 0xFFD59E;
  uint8_t turn = 0;  // quarter turns
  bool autoRotate = false;
  uint8_t rotations = 0xE4;  // for each side that can be up, which turn is right: 2 bits each
  // pages
  uint16_t pageMask = ALL_SKY;
  uint8_t home = P_CLOCK;
  bool cycle = false;  // change pages by itself
  uint16_t cycleSeconds = 15;
  // flyovers, launches and the telescope
  Limits limits = {40, -1.5f, 0};
  Alerts alerts = {5, true, 1, {}};
  bool dayPasses = false, spacex = false;
  ScopeSet scope = {30, 13, ALL_KINDS};
  // alarm and quiet
  Alarm alarm = {false, 17, 0, R_DAILY, 1, 2, 1};
  char ownMsg[32] = "";
  Quiet quiet = {0, false, 22, 7, false};
};

bool loadConfig(Config &c);  // false if there is no Wi-Fi yet
void saveConfig(const Config &c);

// Single settings that the clock changes by itself
void saveTurn(uint8_t turn);
void saveRotations(uint8_t map);
void saveLook(uint8_t look);
void saveTimeZone(const char *tz);
void savePlace(const Place &p);
void saveAlarm(const Alarm &a);
void savePicks(const Picks &k);
void saveQuiet(const Quiet &q);
void saveOrbit(const char *l1, const char *l2);
bool loadOrbit(char l1[80], char l2[80]);

// Notes to itself for after a restart
bool settingsExist();
void askForSetup();      // the next start opens setup, keeping everything saved
bool setupAsked();       // true once, then cleared
void askForHello(bool);  // show the address screen after setup, until it has been touched
bool helloAsked();
