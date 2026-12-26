// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The Waveshare ESP32-S3-Touch-LCD-1.54: screen, touch, buttons, speaker, battery and motion sensor.
#include <stdint.h>

constexpr int LOOKS = 3;
void boardInit();
void boardOff();

// screen
void boardPush(const uint16_t *picture);  // shows 240 x 240 pixels
void boardTurn(int quarterTurns);         // clockwise, for the picture and for touch
void boardLight(int percent);
void boardLook(int n);  // 0..LOOKS-1, different tunings of the panel

// touch and buttons
enum { BTN_BOOT = 0, BTN_PLUS = 4, BTN_PWR = 5 };
bool boardTouch(int &x, int &y);  // true while a finger is down
bool boardBtn(int button);

// sound, played in the background. Sounds are numbered in sounds.h
void boardPlay(int sound);
void boardAlarm(int sound);  // rings until it is called with -1

// battery
bool boardCharging();
int boardBatt();  // percent, -1 unknown

// motion sensor
bool boardHasTilt();
bool boardTilt(float &x, float &y, float &z);  // in g; false if there is no reading
void boardTiltRestart();                       // when its readings make no sense
