// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Getting onto the person's Wi-Fi, or making a small one of its own for setup.
#include <stdint.h>

void wifiInit();
void wifiJoin(const char *ssid, const char *pass);  // keeps trying forever; also starts setting the time
bool wifiUp();
void wifiAddress(char out[16]);  // "--" if there is none

constexpr char SETUP_NETWORK[] = "NightSky-Setup", SETUP_ADDRESS[] = "192.168.4.1";
void wifiSetup(char pass[9]);  // makes the setup network, with a new password, and looks for others nearby
int wifiFound();               // how many it saw, strongest first
const char *wifiFoundName(int i);
