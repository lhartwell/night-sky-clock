// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The whole screen, drawn into fb from what the clock knows.
#include "model.h"

struct Setup {
  const char *network, *pass;
  bool cancel;  // there is something to go back to
};

void uiDraw(const State &s);
void uiSetup(const Setup &s);
void uiMsg(const char *title, const char *detail, bool red = false);
