// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "web.h"
#include <algorithm>
#include <atomic>
#include <iterator>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "esp_http_server.h"
#include "manualpics.h"
#include "rules.h"
#include "settings.h"
#include "sounds.h"
#include "theme.h"
#include "timetext.h"
#include "timing.h"
#include "wifi.h"
#include "worker.h"

// The files in the web folder, built into the program as text
#define WEB_FILE(name, file) extern const char name[] asm("_binary_" file "_start")
WEB_FILE(SETTINGS_CSS, "settings_css");
WEB_FILE(SETTINGS_JS, "settings_js");
WEB_FILE(MANUAL, "manual_html");
WEB_FILE(CREDITS, "credits_html");

#define PAGE_START "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'>"
#define DEGREES "&deg;"

static bool setupMode;
static std::atomic<bool> changed, turning, restarting;
static std::atomic<int> sound = -1;

bool settingsChanged() { return changed.exchange(false); }
bool turnAsked() { return turning.exchange(false); }
int soundAsked() { return sound.exchange(-1); }
bool restartAsked() { return restarting; }

// ---- a page being sent, in parts
namespace {
class Page {
 public:
  explicit Page(httpd_req_t *r) : r(r) { httpd_resp_set_type(r, "text/html; charset=utf-8"); }

  // If the phone goes away in the middle, the rest is skipped: waiting 5 seconds for every part would keep everyone
  // else out for minutes
  void put(const char *s, size_t n) {
    if (n && !gone) gone = httpd_resp_send_chunk(r, s, n) != ESP_OK;
  }
  void put(const char *s) { put(s, strlen(s)); }
  void putf(const char *fmt, ...) __attribute__((format(printf, 2, 3))) {
    char b[420];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    put(b);
  }
  void putEscaped(const char *s) {  // text that a person typed
    for (;; s++) {
      const size_t plain = strcspn(s, "<&\"");
      put(s, plain);
      if (!*(s += plain)) return;
      put(*s == '<' ? "&lt;" : *s == '&' ? "&amp;" : "&quot;");
    }
  }
  void end() {
    if (!ended && !gone) gone = httpd_resp_send_chunk(r, nullptr, 0) != ESP_OK;
    ended = true;
  }
  void empty(const char *status) {
    httpd_resp_set_status(r, status);
    gone = httpd_resp_send(r, nullptr, 0) != ESP_OK;
    ended = true;
  }
  esp_err_t result() {
    end();
    return gone ? ESP_FAIL : ESP_OK;
  }

  // the parts of a form
  void option(int value, const char *text, bool selected) {
    putf("<option value=%d%s>%s</option>", value, selected ? " selected" : "", text);
  }
  void selectStart(const char *label, const char *name) {
    putf("<label>%s</label><select name=%s id=%s>", label, name, name);
  }
  void selectEnd() { put("</select>"); }
  template <size_t N>
  void select(const char *label, const char *name, const char *const (&names)[N], int current) {
    selectStart(label, name);
    options(names, current);
    selectEnd();
  }
  template <size_t N>
  void options(const char *const (&names)[N], int current) {
    for (size_t i = 0; i < N; i++) option(i, names[i], (int)i == current);
  }
  // numbers to choose from. The current one is added if it is not among them
  void selectNumber(const char *label, const char *name, std::initializer_list<int> values, int current,
                    const char *unit = "") {
    char b[24];
    auto add = [&](int v) {
      snprintf(b, sizeof b, "%d%s", v, unit);
      option(v, b, v == current);
    };
    selectStart(label, name);
    if (std::find(values.begin(), values.end(), current) == values.end()) add(current);
    for (int v : values) add(v);
    selectEnd();
  }
  void selectHour(const char *label, const char *name, int current, bool h24) {
    selectStart(label, name);
    for (int h = 0; h < 24; h++) option(h, hourText(h, h24).s, h == current);
    selectEnd();
  }
  void checkbox(const char *label, const char *name, bool on) {
    putf("<label class=k><input type=checkbox name=%s value=1%s>%s</label>", name, on ? " checked" : "", label);
  }
  void checkbox(const char *label, const char *name, int number, bool on) {
    char b[12];
    snprintf(b, sizeof b, "%s%d", name, number);
    checkbox(label, b, on);
  }
  template <size_t N>
  void selectSound(const char *name, char letter, const char *const (&names)[N], int current) {
    putf("<label>Sound</label><div class=c><select name=%s id=%s>", name, name);
    options(names, current);
    putf("</select><button type=button onclick='play(\"%c\"+%s.value)'>Hear it</button></div>", letter, name);
  }
  // What the page showed, so that saving an old page cannot undo a change made since on the clock
  void was(const char *name, int value) { putf("<input type=hidden name=%s value=%d>", name, value); }
  void note(const char *text) { putf("<small>%s</small>", text); }

  httpd_req_t *const r;

 private:
  bool gone = false, ended = false;
};

// What came back from a form
class Form {
 public:
  bool read(httpd_req_t *r) {  // false if it is too long, or did not all arrive
    if (r->content_len >= sizeof body) return false;
    size_t n = 0;
    while (n < r->content_len) {
      const int k = httpd_req_recv(r, body + n, r->content_len - n);
      if (k <= 0) return false;
      n += k;
    }
    body[n] = 0;
    whole = number("full", 0, 1, 0);
    return true;
  }
  bool isWhole() const { return whole; }  // sent by the page itself, with every field in it

  template <size_t N>
  void text(const char *key, char (&out)[N]) const {  // "" if it is missing
    char raw[256];
    int n = 0;
    if (!httpd_query_key_value(body, key, raw, sizeof raw))
      for (const char *p = raw; *p && n < (int)N - 1; p++) {
        if (*p == '%' && p[1] && p[2]) {
          const char hex[] = {p[1], p[2], 0};
          out[n++] = strtol(hex, nullptr, 16);
          p += 2;
        } else {
          out[n++] = *p == '+' ? ' ' : *p;
        }
      }
    out[n] = 0;
  }
  // A whole number, or what it was if it is missing or out of range
  int number(const char *key, int lo, int hi, int was) const {
    char b[12], *end;
    text(key, b);
    const long v = strtol(b, &end, 10);
    return !*b || *end || v < lo || v > hi ? was : v;
  }
  bool ticked(const char *key, bool was) const {  // boxes that are not ticked are simply missing from a form
    return whole ? number(key, 0, 1, 0) : was;
  }
  bool ticked(const char *name, int i) const {
    char key[12];
    snprintf(key, sizeof key, "%s%d", name, i);
    return number(key, 0, 1, 0);
  }

 private:
  char body[3000];
  bool whole = false;
};
}  // namespace

// Only accept forms sent from the clock's own page, reached by its number
static bool fromOurPage(httpd_req_t *r) {
  char host[64] = "", origin[80] = "";
  if (httpd_req_get_hdr_value_str(r, "Host", host, sizeof host)) return false;
  if (host[strspn(host, "0123456789.:")]) return false;
  if (httpd_req_get_hdr_value_str(r, "Origin", origin, sizeof origin) == ESP_ERR_NOT_FOUND) return true;
  return !strncmp(origin, "http://", 7) && !strcmp(origin + 7, host);
}

// Big, readable, and with a way back that keeps what was typed
static void refuse(Page &p, const char *why, const char *status = "400 Bad Request") {
  httpd_resp_set_status(p.r, status);
  p.put(
      PAGE_START
      "<title>Not saved</title><body style='font:20px/1.5 system-ui;background:#080c1c;color:#f2f1ea;"
      "max-width:24em;margin:auto;padding:28px 20px'><h2 style='color:#ffc45c;margin:0 0 10px'>Not saved yet</h2><p>");
  p.put(why);
  p.put(
      "</p><a href=/ onclick='if(history.length>1){history.back();return false}' style='display:block;"
      "text-align:center;background:#ffc45c;color:#080c1c;font-weight:600;padding:14px;border-radius:10px;"
      "text-decoration:none;margin-top:24px'>Go back and fix it</a>");
}

// ---- the settings page, one function for each section
static void section(Page &p, const char *id, const char *title, bool open = false) {
  p.putf("<details id=%s%s><summary>%s</summary><a class=w href=/help#s-%s target=_blank>What do these mean?</a>", id,
         open ? " open" : "", title, id);
}

static void nextSection(Page &p, const char *id, const char *title) {
  p.put("</details>");
  section(p, id, title);
}

static void wifiFields(Page &p, const Config &c) {
  p.put(
      "<label>Your Wi-Fi (2.4 GHz)</label><input name=ssid list=w required maxlength=32 autocapitalize=none value=\"");
  p.putEscaped(c.ssid);
  p.put("\"><datalist id=w>");
  for (int i = 0; i < wifiFound(); i++) {
    if (!*wifiFoundName(i)) continue;
    p.put("<option value=\"");
    p.putEscaped(wifiFoundName(i));
    p.put("\">");
  }
  p.put("</datalist><label>Wi-Fi password</label><input name=pass type=password maxlength=63>");
  if (c.ssid[0]) p.note("Leave the password blank if the Wi-Fi hasn't changed.");
}

static void placeFields(Page &p, const Config &c) {
  p.put("<label>Your location</label><input name=place maxlength=60 placeholder='10001 or Paris, France'");
  if (c.located) {
    p.put(">");
  } else {
    p.put(" required value=\"");
    p.putEscaped(c.place);
    p.put("\">");
  }
  p.note("A ZIP code, a city and state, or a city and country.");
  p.note("Coordinates work too, like <b>40.7, -74.0</b>. Latitude goes first. South and west need a minus sign.");
  if (c.located) {
    p.put("<small>Now: <b>");
    p.putEscaped(c.label);
    p.put("</b>. Leave blank to keep it.</small>");
  }
  static const char *const UNITS[] = {"Imperial (&deg;F and mph)", "Metric (&deg;C and km/h)"};
  static const char *const CLOCKS[] = {"12-hour (6:30 PM)", "24-hour (18:30)"};
  p.select("Units", "unit", UNITS, c.metric);
  p.select("Clock", "clock", CLOCKS, c.h24);
}

static void colorField(Page &p, const char *label, const char *name, int number, unsigned color) {
  p.putf(
      "<label>%s</label><div class=c><input type=color id=p%d value='#%06x'>"
      "<input name=%s id=t%d value='#%06x' pattern='#?[0-9a-fA-F]{6}'></div>",
      label, number, color, name, number, color);
}

static void styleFields(Page &p, const Config &c) {
  static const char *const TUNINGS[] = {"Tuning 1", "Tuning 2", "Tuning 3 (the usual one)"};
  p.select("Style", "theme", STYLE_NAMES, c.theme);
  p.note(
      "<b>Night mode</b> is made for astronomers. The clock's screen shows only red, so your eyes stay adapted to the "
      "dark at the telescope. For a quick switch, tap the clock's middle button twice.");
  colorField(p, "Background color", "bg", 0, c.customBg);
  colorField(p, "Text color", "tx", 1, c.customText);
  p.note("Change either one and the style becomes Custom. In Custom, all the text is one color.");
  p.put("<div id=s></div><div id=m style='color:#ffc45c;font-weight:600;margin-top:8px'></div>");
  p.putf(
      "<label>Brightness: <b id=bo>%d</b>%%</label><input type=range name=bright min=10 max=100 step=10 value=%d "
      "oninput='bo.textContent=value'>",
      c.brightness, c.brightness);
  p.checkbox("Auto-rotate the picture", "rauto", c.autoRotate);
  p.put(
      "<label>If the picture is not upright</label><button type=button onclick='play(\"t\")'>Turn it a quarter turn"
      "</button>");
  p.note(
      "It turns right away. With auto-rotate on, stand the clock the way that comes out wrong first, and it "
      "remembers.");
  p.select("Screen color tuning", "look", TUNINGS, c.look);
  p.was("lookw", c.look);
  p.note("Only needed if colors look washed out. Try each one.");
}

static void pageFields(Page &p, const Config &c) {
  p.put("<h3>Pages to show</h3>");
  p.note("The clock page is always there. Pick the others you want.");
  for (int i = 1; i < SKY_PAGES; i++) p.checkbox(SKY_NAMES[i], "sky", i, pageOn(c.pageMask, i));
  p.put("<h3 class=d>Automatic</h3>");
  p.checkbox("Change pages by itself", "auto", c.cycle);
  p.putf("<label>Seconds on each page</label><input type=number name=autos min=3 max=3600 required value=%d>",
         c.cycleSeconds);
  p.note(
      "Any number from 3 to 3600. After you touch the clock it stays put for that long too, and at least 10 "
      "seconds.");
  p.put("<h3 class=d>Home page</h3>");
  p.select("Go back to this page after a while without a touch", "home", SKY_NAMES, c.home);
  p.put("<small id=ho></small>");
}

static void flyoverList(Page &p, const Config &c) {
  static Pass list[ROWS_SHOWN];
  if (findingPasses())
    return p.put(
        "<small id=busy style='color:#ffc45c'>Working out the new list. It shows up here in about 15 seconds."
        "</small>");
  const int n = upcomingPasses(list, ROWS_SHOWN);
  if (!n) p.note("None to show yet.");
  for (int i = 0; i < n; i++) {
    const Pass &x = list[i];
    const bool on = passOn(c.alerts, x);
    p.putf(
        "<label class=k><input type=checkbox name=pc%d value=1%s><span>%s, %s<small style='margin:0'>Alt. %.0f" DEGREES
        ", magnitude %.1f%s</small></span></label><input type=hidden name=pk%d value=%lu.%d>",
        i, on ? " checked" : "", dateText(localTime(x.start + 30)).s, timeText(x.start, c.h24).s, x.altPeak, x.mag,
        x.day ? ", daytime" : "", i, (unsigned long)x.peak, on);
  }
}

static void flyoverFields(Page &p, const Config &c) {
  p.checkbox("Alert me to all the good ones", "agood", c.alerts.autoGood);
  p.note("To pick single flyovers, use the list below.");
  p.selectNumber("Good means an altitude of at least", "galt",
                 {10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80}, c.limits.minAlt, DEGREES);
  p.selectStart("and at least this bright", "gmag");  // sent as magnitude x 10 + 100
  for (int v = 120; v >= 65; v -= 5) {
    char b[24];
    snprintf(b, sizeof b, "Magnitude %.1f", (v - 100) / 10.f);
    p.option(v, b, v == lroundf(c.limits.maxMag * 10 + 100));
  }
  p.selectEnd();
  p.note("Lower numbers are brighter.");
  static const struct {
    int seconds;
    const char *name;
  } LENGTHS[] = {{0, "Any length"},  {30, "30 seconds"}, {60, "1 minute"},   {120, "2 minutes"},
                 {180, "3 minutes"}, {240, "4 minutes"}, {300, "5 minutes"}, {360, "6 minutes"}};
  p.selectStart("and in view for at least", "gdur");
  for (auto &l : LENGTHS) p.option(l.seconds, l.name, l.seconds == c.limits.minSec);
  p.selectEnd();
  p.note("A pass can be cut short when the station slips into Earth's shadow.");
  p.selectNumber("Warn me this many minutes before", "lead", {1, 2, 3, 5, 10, 15, 20, 30}, c.alerts.lead);
  p.selectSound("snd", 'f', ALERT_SOUND_NAMES, c.alerts.sound);
  p.put("<h3 class=d>The next flyovers</h3>");
  p.checkbox("Include daytime ISS passes", "iday", c.dayPasses);
  p.note(
      "You will almost never see these: the sky is too bright. They get no alert unless you tick them, and they "
      "never count as good ones. Never look near the Sun, least of all with binoculars or a telescope.");
  p.put("<small style='margin-top:14px'>Tick the ones you want an alert for.</small>");
  flyoverList(p, c);
}

static void rocketFields(Page &p, const Config &c) {
  static const char *const ROCKETS[] = {"Every rocket", "SpaceX only"};
  p.select("Show", "lsp", ROCKETS, c.spacex);
  p.note("A launch from a pad within about 310 miles (500 km) of you turns green, because you may be able to see it.");
}

static void telescopeFields(Page &p, const Config &c) {
  p.selectNumber("Lowest altitude that clears your view", "smin",
                 {10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75}, c.scope.minAlt, DEGREES);
  p.selectStart("Look until", "suntil");  // sent as hours after noon; 18 means dawn
  for (int h = 9; h <= 18; h++) p.option(h, h == 18 ? "Dawn" : hourText(h + 12, c.h24).s, h == c.scope.until);
  p.selectEnd();
  p.note("The list covers the time from full darkness until then. Later than that, it shows what is left before dawn.");
  p.put("<label>Show me</label><div id=kn>");
  for (int i = 0; i < KINDS; i++) p.checkbox(KIND_NAMES[i], "kn", i, c.scope.kinds >> i & 1);
  p.put("</div>");
}

static void alarmFields(Page &p, const Config &c) {
  const Alarm &a = c.alarm;
  p.checkbox("Alarm on", "aon", a.on);
  p.putf("<label id=xl>Time</label><input type=hidden name=atime id=at value=%02d:%02d data-was=%02d:%02d>", a.hour,
         a.minute, a.hour, a.minute);
  p.put(
      "<div class=c role=group aria-labelledby=xl><select id=xh aria-label=Hour></select>"
      "<select id=xm aria-label=Minutes></select>"
      "<select id=xp aria-label='AM or PM'><option value=0>AM<option value=12>PM</select></div>");
  p.select("Repeat", "arep", REPEAT_NAMES, a.repeat);
  p.selectSound("asty", 'a', ALARM_SOUND_NAMES, a.style);
  p.selectNumber("Stop by itself after (minutes)", "amin", {1, 2, 3, 5, 10, 15, 20, 30}, a.minutes);
  p.selectStart("What it says", "amsgi");
  p.options(ALARM_TEXTS, a.message);
  p.option(ALARM_MSGS, "My own words", a.message == ALARM_MSGS);
  p.selectEnd();
  p.put("<label>My own words</label><input name=amsg maxlength=28 value=\"");
  p.putEscaped(c.ownMsg);
  p.put("\">");
  p.note("Touch the clock to stop the alarm. It rings even during quiet hours.");
}

static void quietFields(Page &p, const Config &c) {
  const bool napping = c.quiet.until > unixNow();
  p.checkbox("Disable all ISS flyover notification sounds", "qoff", c.quiet.off);
  p.note("Day and night. The clock still shows the alert on its screen.");
  p.checkbox("Going to sleep: silence for 8 hours", "qs", napping);
  p.was("qsw", napping);
  if (napping)
    p.putf("<small>Silent until %s. Untick to bring the sounds back.</small>", timeText(c.quiet.until - 30, c.h24).s);
  else
    p.note("The same as tapping the bell on the clock.");
  p.checkbox("Quiet hours: no flyover sounds between these times", "qn", c.quiet.nightly);
  p.selectHour("From", "qf", c.quiet.from, c.h24);
  p.selectHour("To", "qt", c.quiet.to, c.h24);
  p.note("Any hours you like, day or night. The alarm still rings.");
}

static void settingsPage(Page &p) {
  static Config c;
  loadConfig(c);
  httpd_resp_set_hdr(p.r, "Cache-Control", "no-store");
  p.put(PAGE_START "<title>Night Sky Clock</title><style>");
  p.put(SETTINGS_CSS);
  p.put(
      "</style><h2 style='margin:4px 0'>Night Sky Clock</h2><p style='margin:4px 0 14px'><a href=/help>User manual</a> "
      "&nbsp; <a href=/credits>Credits and license</a></p><form method=post action=/save>"
      "<input type=hidden name=full value=1>");
  if (setupMode) {
    wifiFields(p, c);
    placeFields(p, c);
    p.note("Everything else can be set later from this same page.");
    p.put("<button class=g>Save and start</button></form>");
    return;
  }
  p.put(
      "<p id=hint style='margin:0 0 14px'>Tap a section to open it. New here? Start with the <a href=/help>User "
      "manual</a>.</p>");
  section(p, "place", "Location, time and units", !c.located);
  placeFields(p, c);
  nextSection(p, "style", "Style and screen");
  styleFields(p, c);
  nextSection(p, "pages", "Cycle pages");
  pageFields(p, c);
  nextSection(p, "iss", "ISS flyover alerts");
  flyoverFields(p, c);
  nextSection(p, "rockets", "Rocket launches");
  rocketFields(p, c);
  nextSection(p, "scope", "Telescope");
  telescopeFields(p, c);
  nextSection(p, "alarm", "Alarm");
  alarmFields(p, c);
  nextSection(p, "quiet", "Quiet time");
  quietFields(p, c);
  nextSection(p, "wifi", "Wi-Fi");
  p.put("<p>Connected to <b>");
  p.putEscaped(c.ssid);
  p.put(
      "</b>.</p><p><a href=/wifi>Set up new Wi-Fi</a></p></details>"
      "<div class=f><button class=g id=go>Save</button></div></form><script>const COLORS=[");
  for (int i = 0; i < THEMES; i++) {
    const bool custom = i == T_CUSTOM;
    p.putf("['#%06x','#%06x'],", (unsigned)(custom ? c.customBg : themeColor(i, false)),
           (unsigned)(custom ? c.customText : themeColor(i, true)));
  }
  p.put("]</script><script>");
  p.put(SETTINGS_JS);
  p.put("</script>");
}

// ---- saving. These return what is wrong, or nullptr
static bool readColor(const char *s, uint32_t &out) {
  if (*s == '#') s++;
  if (strlen(s) != 6 || strspn(s, "0123456789abcdefABCDEF") != 6) return false;
  out = strtoul(s, nullptr, 16);
  return true;
}

static const char *readWifi(const Form &f, Config &c) {
  char before[sizeof c.ssid], pass[sizeof c.pass];
  strcpy(before, c.ssid);
  f.text("ssid", c.ssid);
  f.text("pass", pass);
  if (pass[0] || strcmp(before, c.ssid)) strcpy(c.pass, pass);  // blank means the same Wi-Fi as before
  return c.ssid[0] ? nullptr : "Please fill in the Wi-Fi name.";
}

static const char *readPlace(const Form &f, Config &c, bool &moved) {
  char place[sizeof c.place];
  f.text("place", place);
  moved = place[0];
  if (!moved) return c.located ? nullptr : "Please fill in where you are.";
  strcpy(c.place, place);
  c.tz[0] = c.label[0] = 0;
  c.located = parseCoords(place, c.lat, c.lon);  // anything else is looked up after the restart
  if (c.located) snprintf(c.label, sizeof c.label, "%.2f, %.2f", c.lat, c.lon);
  return nullptr;
}

static const char *readColors(const Form &f, Config &c) {
  uint32_t bg = c.customBg, text = c.customText;
  char a[16], b[16];
  f.text("bg", a);
  f.text("tx", b);
  if (f.isWhole() && c.theme != T_CUSTOM) return nullptr;  // the page shows the colors of the chosen style there
  if ((a[0] && !readColor(a, bg)) || (b[0] && !readColor(b, text)))
    return "Color codes need 6 characters, like #1A2B3C.";
  if (contrast(bg, text) < MIN_CONTRAST) return "Those two colors are too alike to read. Make one lighter or darker.";
  c.customBg = bg;
  c.customText = text;
  return nullptr;
}

static const char *readChoices(const Form &f, Config &c) {
  c.theme = f.number("theme", 0, THEMES - 1, c.theme);
  if (const char *wrong = readColors(f, c)) return wrong;
  c.brightness = f.number("bright", 10, 100, c.brightness);
  c.autoRotate = f.ticked("rauto", c.autoRotate);

  if (f.isWhole()) {
    c.pageMask = 1 << P_CLOCK;
    for (int i = 1; i < SKY_PAGES; i++) c.pageMask |= f.ticked("sky", i) << i;
    c.scope.kinds = 0;
    for (int i = 0; i < KINDS; i++) c.scope.kinds |= f.ticked("kn", i) << i;
    if (!c.scope.kinds) return "Please tick at least one kind of telescope target.";
    char own[65];
    f.text("amsg", own);
    toAscii(own, c.ownMsg, 29);
  }
  c.cycle = f.ticked("auto", c.cycle);
  c.cycleSeconds = f.number("autos", 3, 3600, c.cycleSeconds);
  c.home = f.number("home", 0, SKY_PAGES - 1, c.home);
  if (!pageOn(c.pageMask, c.home)) c.home = P_CLOCK;

  c.alerts.autoGood = f.ticked("agood", c.alerts.autoGood);
  c.alerts.lead = f.number("lead", 1, 30, c.alerts.lead);
  c.alerts.sound = f.number("snd", 0, ALERT_SOUNDS - 1, c.alerts.sound);
  c.limits.minAlt = f.number("galt", 10, 80, c.limits.minAlt);
  c.limits.maxMag = (f.number("gmag", 65, 120, lroundf(c.limits.maxMag * 10 + 100)) - 100) / 10.f;
  c.limits.minSec = f.number("gdur", 0, 360, c.limits.minSec) / 10 * 10;
  c.dayPasses = f.ticked("iday", c.dayPasses);
  c.spacex = f.number("lsp", 0, 1, c.spacex);
  c.scope.minAlt = f.number("smin", 10, 75, c.scope.minAlt);
  c.scope.until = f.number("suntil", 9, 18, c.scope.until);

  Alarm &a = c.alarm;
  char time[8];
  int h, m;
  f.text("atime", time);
  if (sscanf(time, "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) a.hour = h, a.minute = m;
  a.on = f.ticked("aon", a.on);
  a.repeat = f.number("arep", 0, REPEATS - 1, a.repeat);
  a.style = f.number("asty", 0, ALARM_STYLES - 1, a.style);
  a.minutes = f.number("amin", 1, 30, a.minutes);
  a.message = f.number("amsgi", 0, ALARM_MSGS, a.message);
  if (a.message == ALARM_MSGS && !c.ownMsg[0]) a.message = 0;

  c.quiet.off = f.ticked("qoff", c.quiet.off);
  c.quiet.nightly = f.ticked("qn", c.quiet.nightly);
  c.quiet.from = f.number("qf", 0, 23, c.quiet.from);
  c.quiet.to = f.number("qt", 0, 23, c.quiet.to);
  return nullptr;
}

// The things that can also be changed on the clock itself. They only count if they were changed on the page
static void saveShared(const Form &f, Config &c) {
  if (const int look = f.number("look", 0, LOOKS - 1, c.look); look != f.number("lookw", 0, LOOKS - 1, look))
    saveLook(c.look = look);

  const double now = unixNow();
  const int nap = f.number("qs", 0, 1, 0);
  if (nap != f.number("qsw", 0, 1, nap) && clockIsSet()) {
    c.quiet.until = nap ? now + 8 * HOUR : 0;
    saveQuiet(c.quiet);
  }

  bool picked = false;
  for (int i = 0; i < ROWS_SHOWN; i++) {  // each flyover came with its time and whether it was ticked
    char key[8], shown[24];
    unsigned long t;
    int was;
    snprintf(key, sizeof key, "pk%d", i);
    f.text(key, shown);
    if (sscanf(shown, "%lu.%d", &t, &was) != 2) continue;
    const bool on = f.ticked("pc", i);
    if (on == !!was || t <= now - 2 * HOUR || t >= now + 20 * DAY) continue;
    pickSet(c.alerts.picks, t, on, now);
    picked = true;
  }
  if (picked) savePicks(c.alerts.picks);
}

static void savedPage(Page &p, bool restart) {
  p.put(PAGE_START);
  if (!setupMode) p.putf("<meta http-equiv=refresh content='%d;url=/'>", restart ? 15 : 2);
  p.put(
      "<body style='font:20px/1.5 system-ui;background:#080c1c;color:#f2f1ea;max-width:24em;margin:auto;"
      "padding:28px 20px'><h2 style='color:#8bd8a0;margin:0 0 10px'>Saved</h2><p>");
  if (setupMode)
    p.put(
        "The clock is restarting.</p><h3 style='color:#ffc45c;margin:24px 0 0'>What to do next</h3>"
        "<ol style='padding-left:24px;margin-top:6px'><li>Put your phone or computer back on <b>the same Wi-Fi</b> you just chose for "
        "the clock. Settings and the manual only open there.<li>In about a minute the clock shows a code. Scan it with "
        "a phone's camera, or type the address below it in any browser.<li>That opens <b>Settings</b> and the <b>User manual</b>. "
        "Bookmark the page so it is easy to find again.</ol><p>Also check that the clock shows the right location.");
  else
    p.put(restart ? "The clock is restarting to look up your new location. Check that it shows the right one."
                  : "The clock is already using it.");
  if (!setupMode) p.put("<p><a href=/ style='color:#7fd6e8'>Back to settings</a>");
}

static void save(Page &p) {
  static Form f;
  static Config c;
  if (!fromOurPage(p.r))
    return refuse(p, "Please open the settings page using the number shown on the clock.", "403 Forbidden");
  if (!f.read(p.r)) return refuse(p, "That was too much text. Please shorten it.");
  loadConfig(c);

  // look at everything before changing anything
  bool moved = false;
  const char *wrong = setupMode ? readWifi(f, c) : nullptr;
  if (!wrong) wrong = readPlace(f, c, moved);
  if (!wrong && !setupMode) wrong = readChoices(f, c);
  if (wrong) return refuse(p, wrong);
  c.metric = f.number("unit", 0, 1, c.metric);
  c.h24 = f.number("clock", 0, 1, c.h24);

  if (setupMode)
    askForHello(true);
  else
    saveShared(f, c);
  saveConfig(c);
  const bool restart = setupMode || moved;
  savedPage(p, restart);
  p.end();  // the phone should have its answer before the clock goes away
  (restart ? restarting : changed) = true;
}

// ---- the other pages
static void creditsPage(Page &p) { p.put(CREDITS); }

static const char *plural(int n) { return n == 1 ? "" : "s"; }

// The manual has marks between backticks: `P3` for picture 3, the others for this clock's own settings
static void manualMark(Page &p, const char *mark, const Config &c) {
  switch (*mark) {
    case 'P':
      if (const size_t i = atoi(mark + 1); i < std::size(MANUAL_PIC)) {
        p.put("<img alt='' src='data:image/png;base64,");
        p.put(MANUAL_PIC[i]);
        p.put("'>");
      }
      break;
    case 'G': {
      const int sec = c.limits.minSec;
      char length[60] = "";
      if (sec % 60)
        snprintf(length, sizeof length, ", and in view for %d seconds or more", sec);
      else if (sec)
        snprintf(length, sizeof length, ", and in view for %d minute%s or more", sec / 60, plural(sec / 60));
      p.putf("<b>Yours is set to an altitude of %.0f" DEGREES
             " or more, magnitude %.1f or brighter%s.</b> You get %d "
             "minute%s of warning.",
             c.limits.minAlt, c.limits.maxMag, length, c.alerts.lead, plural(c.alerts.lead));
      break;
    }
    case 'A':
      if (c.cycle)
        p.putf("<b>Yours change every %d seconds.</b>", c.cycleSeconds);
      else
        p.put("<b>That is off on your clock right now.</b>");
      break;
    case 'L':
      if (const Alarm &a = c.alarm; a.on)
        p.putf("<b>Yours is on.</b> It rings at %s, repeats: %s, and stops by itself after %d minute%s.",
               timeOfDay(a.hour, a.minute, c.h24).s, REPEAT_NAMES[a.repeat], a.minutes, plural(a.minutes));
      else
        p.put("<b>Yours is off right now.</b>");
      break;
    case 'V': p.put(VERSION + 1); break;
  }
}

static void manualPage(Page &p) {
  static Config c;
  loadConfig(c);
  const char *rest = MANUAL;
  while (const char *mark = strchr(rest, '`')) {
    const char *end = strchr(mark + 1, '`');
    if (!end) break;
    p.put(rest, mark - rest);
    manualMark(p, mark + 1, c);
    rest = end + 1;
  }
  p.put(rest);
}

static void playSound(Page &p) {  // f2: flyover sound 2, a3: alarm sound 3, t: turn the picture
  static Form f;
  if (!fromOurPage(p.r) || !f.read(p.r)) return refuse(p, "Please use the settings page.", "403 Forbidden");
  char what[8];
  f.text("s", what);
  const int n = atoi(what + (what[0] != 0));
  if (what[0] == 't') turning = true;
  if (what[0] == 'f' && n >= 0 && n < ALERT_SOUNDS) sound = alertSound(n, false);
  if (what[0] == 'a' && n >= 0 && n < ALARM_STYLES) sound = n;
  p.empty("204 No Content");
}

static void newWifiPage(Page &p) {
  const bool go = p.r->method == HTTP_POST;
  if (go && !fromOurPage(p.r)) return refuse(p, "Please use the settings page.", "403 Forbidden");
  p.put(PAGE_START
        "<title>New Wi-Fi</title><body style='font:18px/1.5 system-ui;background:#080c1c;color:#f2f1ea;"
        "max-width:26em;margin:auto;padding:24px 20px'><h2 style='color:#ffc45c;margin:0'>");
  p.put(go ? "The clock is restarting" : "Set up new Wi-Fi");
  p.put("</h2><p>");
  p.put(
      go ? "Follow the steps on the clock's screen:"
         : "Use this for a new router, a new password, or another place. The clock restarts and leaves this Wi-Fi, so "
           "read the steps first:");
  p.putf(
      "</p><ol style='padding-left:24px'><li>On a phone or computer, join the Wi-Fi network <b>%s</b>. The password is on the "
      "clock's screen.<li>Open <b>%s</b> in your browser.",
      SETUP_NETWORK, SETUP_ADDRESS);
  p.put(
      "<li>Choose the new Wi-Fi, type its password and save.<li>Go back to that same Wi-Fi, then scan the code on the "
      "clock, or type the address below it.</ol><p>Your settings stay until you save new ones. To back out, tap the clock's screen or wait 10 "
      "minutes.</p>");
  if (!go) {
    p.put(
        "<form method=post action=/wifi><button style='font:inherit;font-weight:600;width:100%;padding:14px;border:0;"
        "border-radius:10px;background:#ffc45c;color:#080c1c'>Start now</button></form><p><a href=/ "
        "style='color:#7fd6e8'>Back to settings</a></p>");
    return;
  }
  p.end();
  askForSetup();
  restarting = true;
}

static esp_err_t goHome(httpd_req_t *r, httpd_err_code_t) {  // any other address; phones try some when they join
  httpd_resp_set_hdr(r, "Location", setupMode ? "http://192.168.4.1/" : "/");
  Page p(r);
  p.empty("302 Found");
  return p.result();
}

// ---- the server
template <void (*Show)(Page &)>
static esp_err_t handle(httpd_req_t *r) {
  Page p(r);
  Show(p);
  return p.result();
}

void webStart(bool setup) {
  setupMode = setup;
  httpd_config_t h = HTTPD_DEFAULT_CONFIG();
  h.stack_size = 8192;
  h.lru_purge_enable = true;
  httpd_handle_t server;
  if (httpd_start(&server, &h)) return;
  auto on = [&](const char *uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *)) {
    httpd_uri_t u = {};
    u.uri = uri;
    u.method = method;
    u.handler = handler;
    httpd_register_uri_handler(server, &u);
  };
  on("/", HTTP_GET, handle<settingsPage>);
  on("/save", HTTP_POST, handle<save>);
  on("/play", HTTP_POST, handle<playSound>);
  on("/help", HTTP_GET, handle<manualPage>);
  on("/credits", HTTP_GET, handle<creditsPage>);
  if (!setup) {
    on("/wifi", HTTP_GET, handle<newWifiPage>);
    on("/wifi", HTTP_POST, handle<newWifiPage>);
  }
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, goHome);
}
