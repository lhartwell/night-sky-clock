// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// What time it is, and how to wait.
#include <sys/time.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model.h"

inline double unixNow() {
  timeval t;
  gettimeofday(&t, nullptr);
  return t.tv_sec + t.tv_usec / 1e6;
}
inline bool clockIsSet() { return unixNow() > CLOCK_SET; }
inline int64_t millis() { return esp_timer_get_time() / 1000; }  // since the start
inline void pause(int ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

// Something to do again after a while. The first time is right away
class Timer {
 public:
  bool due() const { return millis() >= at; }
  void again(double minutes) { at = millis() + (int64_t)(minutes * 60000); }
  void againMs(int64_t ms) { at = millis() + ms; }

 private:
  int64_t at = 0;
};
