// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "board.h"
#include <algorithm>
#include <iterator>
#include <math.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sounds.h"

static const char *TAG = "board";
constexpr int W = 240;

// Pins, from Waveshare's own example code
constexpr gpio_num_t PIN_POWER = GPIO_NUM_2, PIN_CHARGING = GPIO_NUM_3, PIN_AMP = GPIO_NUM_7;
constexpr gpio_num_t PIN_I2S_MCLK = GPIO_NUM_8, PIN_I2S_BCLK = GPIO_NUM_9, PIN_I2S_WS = GPIO_NUM_10,
                     PIN_I2S_OUT = GPIO_NUM_12;
constexpr gpio_num_t PIN_LCD_CS = GPIO_NUM_21, PIN_LCD_CLK = GPIO_NUM_38, PIN_LCD_DATA = GPIO_NUM_39,
                     PIN_LCD_RESET = GPIO_NUM_40, PIN_LCD_DC = GPIO_NUM_45, PIN_LCD_LIGHT = GPIO_NUM_46;
constexpr gpio_num_t PIN_SCL = GPIO_NUM_41, PIN_SDA = GPIO_NUM_42, PIN_TOUCH_RESET = GPIO_NUM_47,
                     PIN_TOUCH_INT = GPIO_NUM_48;
constexpr adc_channel_t ADC_BATTERY = ADC_CHANNEL_0;
constexpr int ADDR_TOUCH = 0x15, ADDR_CODEC = 0x18, ADDR_IMU[] = {0x6B, 0x6A};

static void pause(int ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

static void output(gpio_num_t pin, int level) {
  gpio_config_t g = {};
  g.pin_bit_mask = 1ULL << pin;
  g.mode = GPIO_MODE_OUTPUT;
  gpio_config(&g);
  gpio_set_level(pin, level);
}

static void input(gpio_num_t pin) {
  gpio_config_t g = {};
  g.pin_bit_mask = 1ULL << pin;
  g.mode = GPIO_MODE_INPUT;
  g.pull_up_en = GPIO_PULLUP_ENABLE;
  gpio_config(&g);
}

// ---- the chips that share the I2C bus
static i2c_master_bus_handle_t bus;

struct Chip {
  i2c_master_dev_handle_t dev = nullptr;
  bool attach(int address, uint32_t hz) {
    i2c_device_config_t d = {};
    d.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    d.device_address = address;
    d.scl_speed_hz = hz;
    return i2c_master_bus_add_device(bus, &d, &dev) == ESP_OK;
  }
  void detach() {
    i2c_master_bus_rm_device(dev);
    dev = nullptr;
  }
  esp_err_t write(uint8_t reg, uint8_t value) const {
    const uint8_t b[2] = {reg, value};
    return i2c_master_transmit(dev, b, sizeof b, 50);
  }
  esp_err_t read(uint8_t reg, uint8_t *out, int n) const {
    return i2c_master_transmit_receive(dev, &reg, 1, out, n, 50);
  }
  void change(uint8_t reg, uint8_t keep, uint8_t set) const {
    uint8_t v = 0;
    read(reg, &v, 1);
    write(reg, (v & keep) | set);
  }
};
static Chip touch, codec, imu;

static void busInit() {
  i2c_master_bus_config_t c = {};
  c.i2c_port = I2C_NUM_0;
  c.sda_io_num = PIN_SDA;
  c.scl_io_num = PIN_SCL;
  c.clk_source = I2C_CLK_SRC_DEFAULT;
  c.glitch_ignore_cnt = 7;
  c.flags.enable_internal_pullup = 1;
  ESP_ERROR_CHECK(i2c_new_master_bus(&c, &bus));
}

// ---- screen
constexpr int STRIP_ROWS = 24;  // the picture is sent in strips, through a buffer that the SPI hardware can reach
static esp_lcd_panel_handle_t panel;
static esp_lcd_panel_io_handle_t panelIo;
static SemaphoreHandle_t stripSent;
static uint16_t *strip;
static int turn;

static bool IRAM_ATTR onStripSent(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *) {
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(stripSent, &woken);
  return woken;
}

static void lightInit() {
  ledc_timer_config_t t = {};
  t.speed_mode = LEDC_LOW_SPEED_MODE;
  t.duty_resolution = LEDC_TIMER_10_BIT;
  t.freq_hz = 5000;
  t.clk_cfg = LEDC_AUTO_CLK;
  ledc_timer_config(&t);
  ledc_channel_config_t c = {};
  c.gpio_num = PIN_LCD_LIGHT;
  c.speed_mode = LEDC_LOW_SPEED_MODE;
  ledc_channel_config(&c);
}

static void screenInit() {
  constexpr size_t STRIP_BYTES = W * STRIP_ROWS * sizeof(uint16_t);
  stripSent = xSemaphoreCreateBinary();
  strip = (uint16_t *)heap_caps_malloc(STRIP_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  spi_bus_config_t b = {};
  b.sclk_io_num = PIN_LCD_CLK;
  b.mosi_io_num = PIN_LCD_DATA;
  b.miso_io_num = b.quadwp_io_num = b.quadhd_io_num = -1;
  b.max_transfer_sz = STRIP_BYTES + 8;
  ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &b, SPI_DMA_CH_AUTO));
  esp_lcd_panel_io_spi_config_t io = {};
  io.cs_gpio_num = PIN_LCD_CS;
  io.dc_gpio_num = PIN_LCD_DC;
  io.spi_mode = 3;
  io.pclk_hz = 40000000;
  io.trans_queue_depth = 10;
  io.lcd_cmd_bits = io.lcd_param_bits = 8;
  io.on_color_trans_done = onStripSent;
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &panelIo));
  esp_lcd_panel_dev_config_t p = {};
  p.reset_gpio_num = PIN_LCD_RESET;
  p.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
  p.bits_per_pixel = 16;
  ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(panelIo, &p, &panel));
  boardLook(2);
}

struct PanelCommand {
  uint8_t command, count, data[14];
};
// The values in the ST7789 driver that Waveshare ships for this board
static const PanelCommand LOOK_WAVESHARE[] = {
    {0xB2, 5, {0x0C, 0x0C, 0x00, 0x33, 0x33}},
    {0xB7, 1, {0x35}},
    {0xBB, 1, {0x19}},
    {0xC0, 1, {0x2C}},
    {0xC2, 1, {0x01}},
    {0xC3, 1, {0x12}},
    {0xC4, 1, {0x20}},
    {0xC6, 1, {0x0F}},
    {0xD0, 2, {0xA4, 0xA1}},
    {0xE0, 14, {0xF0, 0x09, 0x13, 0x12, 0x12, 0x2B, 0x3C, 0x44, 0x4B, 0x1B, 0x18, 0x17, 0x1D, 0x21}},
    {0xE1, 14, {0xF0, 0x09, 0x13, 0x0C, 0x0D, 0x27, 0x3B, 0x44, 0x4D, 0x0B, 0x17, 0x17, 0x1D, 0x21}}};
// A common alternative
static const PanelCommand LOOK_COMMON[] = {
    {0xB2, 5, {0x0C, 0x0C, 0x00, 0x33, 0x33}},
    {0xB7, 1, {0x35}},
    {0xBB, 1, {0x28}},
    {0xC0, 1, {0x0C}},
    {0xC2, 2, {0x01, 0xFF}},
    {0xC3, 1, {0x10}},
    {0xC4, 1, {0x20}},
    {0xC6, 1, {0x0F}},
    {0xD0, 2, {0xA4, 0xA1}},
    {0xE0, 14, {0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32, 0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17}},
    {0xE1, 14, {0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31, 0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E}}};

void boardLook(int n) {  // a full restart of the panel, then the chosen tuning. 2 = what the chip starts with
  auto send = [](const auto &commands) {
    for (const PanelCommand &c : commands) esp_lcd_panel_io_tx_param(panelIo, c.command, c.data, c.count);
  };
  esp_lcd_panel_reset(panel);
  esp_lcd_panel_init(panel);
  if (n == 0) send(LOOK_WAVESHARE);
  if (n == 1) send(LOOK_COMMON);
  esp_lcd_panel_invert_color(panel, true);
  esp_lcd_panel_disp_on_off(panel, true);
}

void boardTurn(int quarterTurns) { turn = quarterTurns & 3; }

// Where a spot on the panel is in the picture
static void toPicture(int x, int y, int &px, int &py) {
  switch (turn) {
    case 1: px = y, py = W - 1 - x; break;
    case 2: px = W - 1 - x, py = W - 1 - y; break;
    case 3: px = W - 1 - y, py = x; break;
    default: px = x, py = y;
  }
}

void boardPush(const uint16_t *picture) {
  // moving right on the panel always moves the same number of places in the picture
  static const int STEP[4] = {1, -W, -1, W};
  const int step = STEP[turn];
  for (int top = 0; top < W; top += STRIP_ROWS) {
    uint16_t *out = strip;
    for (int y = top; y < top + STRIP_ROWS; y++) {
      int px, py;
      toPicture(0, y, px, py);
      const uint16_t *in = picture + py * W + px;
      for (int x = 0; x < W; x++, in += step) *out++ = __builtin_bswap16(*in);
    }
    if (esp_lcd_panel_draw_bitmap(panel, 0, top, W, top + STRIP_ROWS, strip) == ESP_OK)
      xSemaphoreTake(stripSent, pdMS_TO_TICKS(200));
  }
}

void boardLight(int percent) {
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, percent * 1023 / 100);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

// ---- touch and buttons
static void touchInit() {
  input(PIN_TOUCH_INT);
  output(PIN_TOUCH_RESET, 0);
  pause(20);
  gpio_set_level(PIN_TOUCH_RESET, 1);
  pause(80);
  touch.attach(ADDR_TOUCH, 400000);
  touch.write(0xFE, 0x01);  // stay awake
}

bool boardTouch(int &x, int &y) {
  uint8_t b[5];
  if (touch.read(0x02, b, sizeof b)) return false;
  const int fingers = b[0] & 0x0F, panelX = (b[1] & 0x0F) << 8 | b[2], panelY = (b[3] & 0x0F) << 8 | b[4];
  if (fingers < 1 || fingers > 2 || panelX >= W || panelY >= W) return false;
  toPicture(panelX, panelY, x, y);
  return true;
}

bool boardBtn(int button) { return gpio_get_level((gpio_num_t)button) == 0; }

// ---- sound
constexpr int RATE = 16000, FRAME = 480;  // samples in a second, and in each piece of 30 ms
static i2s_chan_handle_t speaker;
static bool audioOk;
static QueueHandle_t soundQueue;
static volatile int ringing = -1;

static bool playingAlarm;

static void wave(int ms, Tone tone) {  // returns early if this was an alarm and it has been stopped
  static int16_t frame[FRAME * 2];     // left and right
  const int n = ms * (RATE / 1000);
  for (int k = 0; k < n && !(playingAlarm && ringing < 0);) {
    for (int i = 0; i < FRAME; i++, k++) {
      const float v = k < n ? std::clamp(tone(k / (float)RATE), -1.f, 1.f) : 0;
      frame[i * 2] = frame[i * 2 + 1] = (int16_t)(v * 11000);
    }
    size_t written;
    i2s_channel_write(speaker, frame, sizeof frame, &written, 200);
  }
}

static void soundTask(void *) {
  for (;;) {
    int sound = -1;
    if (ringing < 0 && !xQueueReceive(soundQueue, &sound, pdMS_TO_TICKS(100))) continue;
    if (!audioOk) {
      pause(100);
      continue;
    }
    i2s_channel_enable(speaker);
    gpio_set_level(PIN_AMP, 1);
    pause(30);
    playingAlarm = sound < 0;
    if (playingAlarm)
      for (int round = 0, style; (style = ringing) >= 0; round++) playRound(style, round, wave);
    else
      playRound(sound, 6, wave);
    playingAlarm = false;
    wave(180, [](float) { return 0.f; });  // let the last of it out before the power goes
    gpio_set_level(PIN_AMP, 0);
    i2s_channel_disable(speaker);
  }
}

void boardAlarm(int sound) { ringing = sound; }
void boardPlay(int sound) { xQueueSend(soundQueue, &sound, 0); }

static bool codecInit() {  // ES8311, in the same order as Espressif's driver: 16 kHz, 4.096 MHz MCLK, 16-bit, slave
  if (!codec.attach(ADDR_CODEC, 100000) || codec.write(0x00, 0x1F)) return false;
  pause(20);
  codec.write(0x00, 0x00);
  codec.write(0x00, 0x80);
  // clocks
  codec.write(0x01, 0x3F);
  codec.change(0x06, 0xDF, 0);
  codec.change(0x02, 0x07, 0);
  codec.write(0x03, 0x10);
  codec.write(0x04, 0x10);
  codec.write(0x05, 0x00);
  codec.change(0x06, 0xE0, 3);
  codec.change(0x07, 0xC0, 0);
  codec.write(0x08, 0xFF);
  // format
  codec.change(0x00, 0xBF, 0);
  codec.write(0x09, 0x0C);
  codec.write(0x0A, 0x0C);
  // power up, then volume
  codec.write(0x0D, 0x01);
  codec.write(0x0E, 0x02);
  codec.write(0x12, 0x00);
  codec.write(0x13, 0x10);
  codec.write(0x1C, 0x6A);
  codec.write(0x37, 0x08);
  codec.write(0x32, 191);
  return true;
}

static bool speakerInit() {
  output(PIN_AMP, 0);
  i2s_chan_config_t c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  if (i2s_new_channel(&c, &speaker, nullptr)) return false;
  i2s_std_config_t s = {};
  s.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE);
  s.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  s.gpio_cfg.mclk = PIN_I2S_MCLK;
  s.gpio_cfg.bclk = PIN_I2S_BCLK;
  s.gpio_cfg.ws = PIN_I2S_WS;
  s.gpio_cfg.dout = PIN_I2S_OUT;
  s.gpio_cfg.din = I2S_GPIO_UNUSED;
  return i2s_channel_init_std_mode(speaker, &s) == ESP_OK;
}

static void audioInit() {
  audioOk = speakerInit() && codecInit();
  if (!audioOk) ESP_LOGW(TAG, "no audio");
  soundQueue = xQueueCreate(2, sizeof(int));
  xTaskCreate(soundTask, "sound", 4096, nullptr, 6, nullptr);
}

// ---- battery
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t adcCurve;

static void batteryInit() {
  adc_oneshot_unit_init_cfg_t u = {};
  u.unit_id = ADC_UNIT_1;
  if (adc_oneshot_new_unit(&u, &adc)) return;
  adc_oneshot_chan_cfg_t c = {};
  c.atten = ADC_ATTEN_DB_12;
  c.bitwidth = ADC_BITWIDTH_DEFAULT;
  adc_oneshot_config_channel(adc, ADC_BATTERY, &c);
  adc_cali_curve_fitting_config_t f = {};
  f.unit_id = ADC_UNIT_1;
  f.chan = ADC_BATTERY;
  f.atten = ADC_ATTEN_DB_12;
  f.bitwidth = ADC_BITWIDTH_DEFAULT;
  if (adc_cali_create_scheme_curve_fitting(&f, &adcCurve)) adcCurve = nullptr;
}

bool boardCharging() { return gpio_get_level(PIN_CHARGING) == 0; }

int boardBatt() {
  if (!adc || !adcCurve) return -1;
  int sum = 0;
  for (int i = 0; i < 8; i++) {
    int raw, mv;
    if (adc_oneshot_read(adc, ADC_BATTERY, &raw) || adc_cali_raw_to_voltage(adcCurve, raw, &mv)) return -1;
    sum += mv;
  }
  const float v = sum / 8 * 3 / 1000.f;  // the board divides the voltage by three
  if (v < 2.5f) return -1;               // no battery
  static const struct {
    float volts, percent;
  } CURVE[] = {{3.3f, 0}, {3.6f, 10}, {3.7f, 25}, {3.75f, 40}, {3.85f, 60}, {3.95f, 80}, {4.12f, 100}};
  if (v <= CURVE[0].volts) return 0;
  for (size_t i = 1; i < std::size(CURVE); i++) {
    const auto &a = CURVE[i - 1], &b = CURVE[i];
    if (v < b.volts) return a.percent + (b.percent - a.percent) * (v - a.volts) / (b.volts - a.volts);
  }
  return 100;
}

// ---- motion sensor, a QMI8658
// Bit 7 of register 3 starts a self-test, so it must stay 0. The gyroscope is only used as a second way to wake it up
static bool imuStart(bool withGyro) {
  esp_err_t e = imu.write(0x60, 0xB0);  // reset
  pause(100);
  e |= imu.write(0x02, 0x40);
  e |= imu.write(0x08, 0x00);
  e |= imu.write(0x03, 0x15);
  if (withGyro) e |= imu.write(0x04, 0x55);
  e |= imu.write(0x08, withGyro ? 0x03 : 0x01);
  pause(30);
  return e == ESP_OK;
}

static void imuInit() {
  for (int address : ADDR_IMU) {
    uint8_t id = 0;
    if (!imu.attach(address, 400000)) continue;
    if (!imu.read(0x00, &id, 1) && id == 0x05) {
      imuStart(false);
      return;
    }
    imu.detach();
  }
  ESP_LOGW(TAG, "no motion sensor");
}

bool boardHasTilt() { return imu.dev; }

void boardTiltRestart() {
  static bool withGyro = false;
  if (!imu.dev) return;
  withGyro = !withGyro;
  const bool ok = imuStart(withGyro);
  ESP_LOGW(TAG, "restarted the motion sensor, gyroscope %s: %s", withGyro ? "on" : "off", ok ? "ok" : "failed");
}

bool boardTilt(float &x, float &y, float &z) {
  uint8_t b[6];
  if (!imu.dev || imu.read(0x35, b, sizeof b)) return false;
  auto g = [&](int i) { return (int16_t)(b[i] | b[i + 1] << 8) / 8192.f; };
  x = g(0), y = g(2), z = g(4);
  return true;
}

// ---- all of it
void boardInit() {
  esp_log_level_set("i2c.master", ESP_LOG_NONE);
  output(PIN_POWER, 1);  // keeps the battery connected
  for (gpio_num_t pin : {(gpio_num_t)BTN_BOOT, (gpio_num_t)BTN_PLUS, (gpio_num_t)BTN_PWR, PIN_CHARGING}) input(pin);
  lightInit();
  screenInit();
  busInit();
  touchInit();
  batteryInit();
  imuInit();
  audioInit();
}

void boardOff() {
  boardLight(0);
  while (boardBtn(BTN_PWR)) pause(20);
  gpio_set_level(PIN_POWER, 0);
  pause(1500);
}
