// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The pages a phone opens: settings, the manual, credits, and new Wi-Fi.
void webStart(bool setup);  // setup: only the few questions of the first start

// What someone did on a page. Each of these is true, or has a value, once
bool settingsChanged();  // saved, and can be applied straight away
bool turnAsked();        // turn the picture a quarter
int soundAsked();        // a sound to try, or -1
bool restartAsked();     // stays true
