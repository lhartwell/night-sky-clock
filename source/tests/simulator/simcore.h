// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#ifdef __cplusplus
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <math.h>
typedef int esp_err_t;
typedef uint32_t nvs_handle_t;
typedef uint32_t TickType_t;
typedef int BaseType_t;
typedef void *SemaphoreHandle_t;
typedef void *TaskHandle_t;
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(x) (x)
#define ESP_LOGI(t, ...) ((void)0)
#define ESP_LOGW(t, ...) ((void)0)
#define ESP_LOGE(t, ...) ((void)0)
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
#define NVS_READONLY 0
#define NVS_READWRITE 1
int64_t esp_timer_get_time();
void vTaskDelay(uint32_t);
int simClock(struct timeval *, void *);
#define gettimeofday simClock
SemaphoreHandle_t xSemaphoreCreateMutex();
int xSemaphoreTake(SemaphoreHandle_t, uint32_t);
int xSemaphoreGive(SemaphoreHandle_t);
int xTaskCreatePinnedToCore(void (*)(void *), const char *, int, void *, int, TaskHandle_t *, int);
[[noreturn]] void esp_restart();

inline int esp_task_wdt_add(void *) {
  return 0;
}

inline int esp_task_wdt_reset() {
  return 0;
}

inline void *heap_caps_malloc(size_t n, int) {
  return calloc(1, n);
}

inline void *heap_caps_malloc_prefer(size_t n, int, ...) {
  return calloc(1, n);
}

inline size_t heap_caps_get_free_size(int) {
  return 182 * 1024;
}

inline size_t heap_caps_get_largest_free_block(int) {
  return 40000;
}

inline size_t heap_caps_get_minimum_free_size(int) {
  return 60000;
}

inline int nvs_flash_init() {
  return 0;
}

inline int nvs_flash_deinit() {
  return 0;
}

int nvs_flash_erase();
int nvs_open(const char *, int, nvs_handle_t *);

inline void nvs_close(nvs_handle_t) {}

inline int nvs_commit(nvs_handle_t) {
  return 0;
}

int nvs_erase_key(nvs_handle_t, const char *);
#define N(T, S)                                     \
  int nvs_get_##S(nvs_handle_t, const char *, T *); \
  int nvs_set_##S(nvs_handle_t, const char *, T);
N(uint8_t, u8)
N(uint16_t, u16) N(uint32_t, u32)
#undef N
    int nvs_get_str(nvs_handle_t, const char *, char *, size_t *);
int nvs_set_str(nvs_handle_t, const char *, const char *);
int nvs_get_blob(nvs_handle_t, const char *, void *, size_t *);
int nvs_set_blob(nvs_handle_t, const char *, const void *, size_t);
#endif
