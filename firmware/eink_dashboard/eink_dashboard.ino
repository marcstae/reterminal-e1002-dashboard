// reTerminal E1002 (ESP32-S3, 7.3" E Ink Spectra 6) — Kalender / Wetter / SRF-News
//
// Cycle: wake -> Wi-Fi -> NTP -> update check (ota.cpp) -> download (HTTPS, certificate-checked) -> render ->
// full refresh -> deep sleep until the next :00/:30 (night pause 23-06, one refresh at 00:00).
// In between it wakes shortly to see who is home and redraws only if that changed.
// Every refresh shows a new SRF story: the best-ranked top story not shown yet.
// Buttons wake the device: right/middle = next story + refresh, left = SRF story <-> NASA picture of the day.
//
// Board: "ESP32S3 Dev Module", Flash 32MB, PSRAM OPI, partitions "32M Flash (4.8MB APP/22MB LittleFS)",
// USB CDC on boot disabled (logs go to the CH340 at 115200).

#include <Arduino.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <NetworkClientSecure.h>
#include <SPI.h>
#include <SensirionI2cSht4x.h>
#include <WiFi.h>
#include <Preferences.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <GxEPD2_EPD.h>
#include <epd7c/GxEPD2_730c_GDEP073E01.h>
#include <esp_sleep.h>
#include <esp_sntp.h>
#include <esp_timer.h>

#include "config.h"
#include "secrets.h"
#include "net.h"
#include "ota.h"
#include "src/core/air.h"
#include "src/core/apod.h"
#include "src/core/canvas.h"
#include "src/core/dither.h"
#include "src/core/fuel.h"
#include "src/core/home.h"
#include "src/core/ics.h"
#include "src/core/image.h"
#include "src/core/layout.h"
#include "src/core/news.h"
#include "src/core/panel.h"
#include "src/core/timeutil.h"
#include "src/core/weather.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

// ---------------------------------------------------------------- pins (Seeed reTerminal E1002)
static const int EPD_SCK = 7, EPD_MOSI = 9, EPD_CS = 10, EPD_DC = 11, EPD_RST = 12, EPD_BUSY = 13;
static const int KEY_RIGHT = 3, KEY_MIDDLE = 4, KEY_LEFT = 5;
static const int LED_PIN = 6;  // active low
static const int I2C_SDA = 19, I2C_SCL = 20;
static const int BAT_ADC = 1, BAT_EN = 21;

#ifndef HOME_PEOPLE
#define HOME_PEOPLE {}
#endif
static const std::vector<Person> PEOPLE = HOME_PEOPLE;  // in secrets.h: who is home
#ifndef HOME_GUEST
#define HOME_GUEST {}
#endif
static const Person GUEST = HOME_GUEST;  // in secrets.h: bonus level of the party

// ---------------------------------------------------------------- state kept across deep sleep
// stories shown so far (ids, oldest first) and how far the left button went back in them
enum { NEWS_NEXT, NEWS_FORWARD, NEWS_STAY };  // what the wake-up asks for (int: Arduino prototypes)
#define NEWS_HISTORY 48  // about one day of refreshes
RTC_DATA_ATTR uint32_t g_hist[NEWS_HISTORY];
RTC_DATA_ATTR int g_histN = 0;
RTC_DATA_ATTR int g_back = 0;
RTC_DATA_ATTR int g_failures = 0;
RTC_DATA_ATTR uint8_t g_bssid[6];
RTC_DATA_ATTR int32_t g_channel = 0;
RTC_DATA_ATTR uint32_t g_boots = 0;
RTC_DATA_ATTR char g_lastFrame[24] = "boot";
RTC_DATA_ATTR float g_fuel = NAN;     // last station price and when it was fetched
RTC_DATA_ATTR time_t g_fuelAt = 0;
// screen care: seconds asleep since the panel last changed, and whether the "battery empty"
// notice is showing (Seeed: refresh at least daily, clear the screen when the device is not used)
RTC_DATA_ATTR uint32_t g_quietS = 0;
RTC_DATA_ATTR bool g_emptyShown = false;
// ventilation coach: the advice of the last refresh (AirAdvice::Kind), big reminders in a row, no big
// reminder before this time, the big reminder is on the panel now (the right button hides it)
RTC_DATA_ATTR int g_airKind = AirAdvice::NONE;
RTC_DATA_ATTR bool g_airOnScreen = false;
RTC_DATA_ATTR int g_airShows = 0;
RTC_DATA_ATTR time_t g_airPauseUntil = 0;
// indoor humidity of the last refreshes (for the coach's 12-hour graph), oldest first
#define RH_HISTORY 48
RTC_DATA_ATTR uint32_t g_rhT[RH_HISTORY];
RTC_DATA_ATTR uint8_t g_rhV[RH_HISTORY];
RTC_DATA_ATTR int g_rhN = 0;
// who is home as shown on the panel, and whether the next timer wake-up only looks for a change
RTC_DATA_ATTR char g_home[16] = "";
RTC_DATA_ATTR bool g_homeCheck = false;
RTC_DATA_ATTR time_t g_dataAt = 0;  // the last refresh that could download everything it shows
RTC_DATA_ATTR float g_fuelAvg = NAN;  // Swiss average, date of TCS's row, when it was fetched
RTC_DATA_ATTR time_t g_fuelAvgDate = 0, g_fuelAvgAt = 0;
// which firmware wrote the values above: after an update that was rolled back, the old firmware wakes
// from deep sleep with RTC memory laid out by the new one (a reset loads the initial values instead)
static const uint32_t RTC_LAYOUT = 0x5A17C0DEu ^ (uint32_t)FW_VERSION;
RTC_DATA_ATTR uint32_t g_rtcLayout = 0;

static void resetRtcState() {
  g_histN = g_back = g_failures = 0;
  g_channel = 0;
  g_boots = 0;
  strcpy(g_lastFrame, "boot");
  g_fuel = g_fuelAvg = NAN;
  g_fuelAt = g_fuelAvgDate = g_fuelAvgAt = 0;
  g_quietS = 0;
  g_emptyShown = false;
  g_airKind = AirAdvice::NONE;
  g_airOnScreen = false;
  g_airShows = 0;
  g_airPauseUntil = 0;
  g_rhN = 0;
  g_home[0] = 0;
  g_homeCheck = false;
  g_dataAt = 0;
  otaResetState();
  g_rtcLayout = RTC_LAYOUT;
}

// a new firmware is confirmed by hand (otaConfirm) once it works, not already at start (core default).
// extern "C": the core declares the weak default in a C file; a C++ definition would not replace it.
extern "C" bool verifyRollbackLater() { return true; }

SPIClass hspi(HSPI);
GxEPD2_730c_GDEP073E01 epd(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY);

#define LOG(...) Serial.printf(__VA_ARGS__)

// ---------------------------------------------------------------- helpers (download/cache: net.cpp)
static bool connectWifi() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("eink-dashboard");
  for (int pass = 0; pass < 2; pass++) {
    bool fast = pass == 0 && g_channel > 0;
    if (pass == 0 && !fast) continue;
    if (fast) WiFi.begin(WIFI_SSID, WIFI_PASS, g_channel, g_bssid);
    else WiFi.begin(WIFI_SSID, WIFI_PASS);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < (fast ? 8000u : 20000u)) delay(100);
    if (WiFi.status() == WL_CONNECTED) {
      memcpy(g_bssid, WiFi.BSSID(), 6);
      g_channel = WiFi.channel();
      LOG("Wi-Fi ok (%s, ch %d, %d dBm) in %u ms\n", fast ? "fast" : "scan", (int)g_channel, (int)WiFi.RSSI(),
          (unsigned)(millis() - t0));
      return true;
    }
    WiFi.disconnect();
    g_channel = 0;
  }
  LOG("Wi-Fi failed (status %d)\n", (int)WiFi.status());
  return false;
}

static bool syncTime() {
  configTzTime(TZ_INFO, NTP_1, NTP_2);
  uint32_t t0 = millis();
  struct tm tm;
  while (millis() - t0 < 10000) {
    if (getLocalTime(&tm, 200) && tm.tm_year + 1900 >= 2025) return true;
  }
  return time(nullptr) > 1735689600;  // RTC still has a plausible time from before deep sleep
}

static int batteryPercent(float& volts) {
  pinMode(BAT_EN, OUTPUT);
  digitalWrite(BAT_EN, HIGH);
  delay(10);
  analogReadResolution(12);
  analogSetPinAttenuation(BAT_ADC, ADC_11db);
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(BAT_ADC);
  digitalWrite(BAT_EN, LOW);
  volts = mv / 8.0f / 1000.0f * 2.0f;
  if (volts < 2.5f) return -1;  // no battery / not measurable
  static const float V[] = {3.30f, 3.60f, 3.70f, 3.75f, 3.80f, 3.85f, 3.95f, 4.05f, 4.15f};
  static const int P[] = {0, 8, 20, 35, 50, 62, 75, 88, 100};
  if (volts <= V[0]) return 0;
  for (int i = 1; i < 9; i++)
    if (volts <= V[i]) return (int)lroundf(P[i - 1] + (P[i] - P[i - 1]) * (volts - V[i - 1]) / (V[i] - V[i - 1]));
  return 100;
}

static void readClimate(float& t, float& h) {
  Wire.begin(I2C_SDA, I2C_SCL);
  SensirionI2cSht4x sht;
  sht.begin(Wire, SHT40_I2C_ADDR_44);
  float tt, hh;
  if (sht.measureHighPrecision(tt, hh) == 0) { t = tt; h = hh; }
}

// ---------------------------------------------------------------- display
// Light sleep until BUSY rises, at most 1 s (timeouts and the watchdog go on). Wi-Fi must be off.
static void napWhileBusy(const void*) {
  Serial.flush();
  gpio_wakeup_enable((gpio_num_t)EPD_BUSY, GPIO_INTR_HIGH_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_sleep_enable_timer_wakeup(1000000ULL);
  if (esp_light_sleep_start() != ESP_OK) delay(1);  // BUSY is already high, or sleep is not possible now
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
  gpio_wakeup_disable((gpio_num_t)EPD_BUSY);
}

static bool showOnPanel(const uint8_t* px) {
  WiFi.mode(WIFI_OFF);  // still on when a message is shown; light sleep needs it off
  static const uint8_t NATIVE[6] = {0x0, 0x1, 0x2, 0x3, 0x5, 0x6};  // black white yellow red blue green
  const size_t n = Canvas::W * Canvas::H / 2;
  uint8_t* packed = (uint8_t*)ps_malloc(n);
  if (!packed) { LOG("no memory for panel buffer\n"); return false; }
  g_airOnScreen = false;  // whatever comes now replaces the coach (the dashboard sets it again)
  for (size_t i = 0; i < n; i++) packed[i] = (NATIVE[px[2 * i] % 6] << 4) | NATIVE[px[2 * i + 1] % 6];
  hspi.begin(EPD_SCK, -1, EPD_MOSI, -1);
  epd.selectSPI(hspi, SPISettings(4000000, MSBFIRST, SPI_MODE0));
  epd.setBusyCallback(napWhileBusy);
  epd.init(115200, true, 10, false);  // 115200 = print busy timings
  uint32_t t0 = millis();
  epd.writeNative(packed, nullptr, 0, 0, Canvas::W, Canvas::H, true, false, false);
  const uint32_t start = millis();
  epd.refresh(false);
  // GxEPD2 returns after 20 s. A real refresh takes much longer than a brief BUSY pulse.
  const uint32_t busy = panel::waitRefresh(start, [] { return millis(); }, [] { return digitalRead(EPD_BUSY) == LOW; },
                                           [] { napWhileBusy(nullptr); }, [] { delay(5); });
  if (digitalRead(EPD_BUSY) != LOW) epd.hibernate();
  free(packed);
  if (!busy) {
    LOG("panel: no completed refresh (%u ms)\n", (unsigned)(millis() - start));
    return false;
  }
  g_quietS = 0;
  LOG("panel refreshed in %u ms\n", (unsigned)(millis() - t0));
  return true;
}

// ---------------------------------------------------------------- sleep scheduling
static time_t nextWake(time_t now) {
  const int step = REFRESH_MINUTES * 60;
  time_t t = (now / step + 1) * step + 20;  // just after the next :00 / :30
  struct tm lt;
  localtime_r(&t, &lt);
  int64_t day = tu::localDay(t);
  if (lt.tm_hour >= NIGHT_FROM_HOUR) {
    t = tu::localMidnight(day + 1) + 20;  // one refresh at midnight for the new date
  } else if (lt.tm_hour < NIGHT_TO_HOUR && !(lt.tm_hour == 0 && lt.tm_min == 0)) {
    int y, m, d;
    tu::civilFromDays(day, y, m, d);
    t = tu::localMake(y, m, d, NIGHT_TO_HOUR, 0, 20);
  }
  return t;
}

// both ways into deep sleep: LED off (held), buttons wake the device (with pull-ups)
static void armWakeUp() {
  digitalWrite(LED_PIN, HIGH);
  gpio_hold_en((gpio_num_t)LED_PIN);
  uint64_t mask = (1ULL << KEY_RIGHT) | (1ULL << KEY_MIDDLE) | (1ULL << KEY_LEFT);
  for (int p : {KEY_RIGHT, KEY_MIDDLE, KEY_LEFT}) {
    rtc_gpio_pullup_en((gpio_num_t)p);
    rtc_gpio_pulldown_dis((gpio_num_t)p);
  }
  esp_sleep_enable_ext1_wakeup(mask, ESP_EXT1_WAKEUP_ANY_LOW);
}

// seconds = 0: no timer, only a button wakes the device (pause)
static void sleepFor(uint64_t seconds) {
  if (seconds) {
    if (seconds < 60) seconds = 60;
    if (seconds > 12 * 3600) seconds = 12 * 3600;
    g_quietS += (uint32_t)seconds;
    LOG("sleeping %llu s\n", (unsigned long long)seconds);
  } else {
    LOG("sleeping until a button is pressed\n");
  }
  Serial.flush();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  if (seconds) esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
  else esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);  // still set by napWhileBusy()
  armWakeUp();
  esp_deep_sleep_start();
}

// The next full refresh, or before that (not at night) a short look at who is home.
static void sleepUntilNext() {
  const time_t now = time(nullptr);
  time_t full = nextWake(now);
  if (home::nobody(g_home, PEOPLE.size()))  // but always at midnight; 5 min: the data came a little after the wake-up
    while (full - g_dataAt < EMPTY_REFRESH_HOURS * 3600 - 300 && tu::localDay(full) == tu::localDay(now))
      full = nextWake(full);
  const time_t look = (now / (HOME_CHECK_MINUTES * 60) + 1) * (HOME_CHECK_MINUTES * 60) + 20;
  struct tm lt;
  localtime_r(&look, &lt);
  g_homeCheck = !PEOPLE.empty() && look < full && lt.tm_hour >= NIGHT_TO_HOUR && lt.tm_hour < NIGHT_FROM_HOUR;
  sleepFor((uint64_t)((g_homeCheck ? look : full) - now));
}

static void watchdogFired(void*) {  // never stay awake longer than ~3 minutes
  LOG("watchdog: still awake after 180 s, sleeping %d min\n", RETRY_MINUTES);
  g_quietS += RETRY_MINUTES * 60;
  esp_sleep_enable_timer_wakeup(RETRY_MINUTES * 60 * 1000000ULL);
  armWakeUp();
  esp_deep_sleep_start();
}

// true if the button that woke the device is still held after LONG_PRESS_MS
static bool longPress(int pin) {
  rtc_gpio_deinit((gpio_num_t)pin);
  pinMode(pin, INPUT_PULLUP);
  uint32_t t0 = millis();
  while (digitalRead(pin) == LOW) {
    if (millis() - t0 >= LONG_PRESS_MS) return true;
    delay(20);
  }
  return false;
}

// ---------------------------------------------------------------- news

// Timer: a new story, chosen by the time of day. Right/middle button: the most important new story.
// After the coach was hidden: the same story again.
static void chooseStory(const std::vector<std::vector<NewsItem>>& feeds, const std::vector<NewsItem>& pool,
                        int move, Model& m) {
  bool fromHistory = false;
  if (move == NEWS_STAY && g_histN > 0) fromHistory = true;  // the coach was hidden: same story again
  else if (move == NEWS_FORWARD && g_back > 0) { g_back--; fromHistory = true; }
  else g_back = 0;
  if (fromHistory) {
    // stories that left the feeds are skipped: the hidden coach goes on into the past, forward towards the newest
    auto find = [&](int back) -> const NewsItem* {
      uint32_t id = g_hist[g_histN - 1 - back];
      for (auto& feed : feeds)
        for (auto& n : feed)
          if (news::storyId(n) == id) return &n;
      return nullptr;
    };
    const NewsItem* hit = nullptr;
    int dir = move == NEWS_FORWARD ? -1 : 1;
    for (int b = g_back; !hit && b >= 0 && b < g_histN; b += dir)
      if ((hit = find(b))) g_back = b;
    if (hit) m.news = *hit;
    else g_back = 0;  // none of them is in the feeds any more: a new story
    fromHistory = hit != nullptr;
  }
  // when someone usually looks (or just pressed a button): the most important story,
  // otherwise one from rank NEWS_TOP + 1 on, so the important ones are not wasted
  static const news::Window LOOK[] = NEWS_LOOK_TIMES;
  bool look = move != NEWS_NEXT || news::inWindows(m.now, LOOK, sizeof LOOK / sizeof LOOK[0]);
  if (!fromHistory) {
    int i = news::choose(pool, std::vector<uint32_t>(g_hist, g_hist + g_histN), look, NEWS_TOP);
    if (i < 0) return;
    m.news = pool[i];
    if (g_histN == NEWS_HISTORY) memmove(g_hist, g_hist + 1, sizeof(uint32_t) * --g_histN);
    g_hist[g_histN++] = news::storyId(m.news);
  }
  m.newsOk = true;
  LOG("  news (%s, %s, %d shown, %d top stories): %s\n", fromHistory ? "back" : "new",
      look ? "look time" : "in between", g_histN, (int)pool.size(), m.news.title.c_str());
}

// ---------------------------------------------------------------- NASA picture of the day (left button)
// The choice lives in NVS, so it survives power loss and firmware updates (RTC memory does not).
static bool apodChosen() {
  Preferences p;
  if (!p.begin("ui", true)) return false;
  bool v = p.getBool("apod", false);
  p.end();
  return v;
}
static void chooseApod(bool on) {
  Preferences p;
  if (!p.begin("ui", false)) return;
  p.putBool("apod", on);
  p.end();
}

// The feed (first item only, about 13 KB of 400 KB) only when the next day's picture is due.
static void loadApod(Model& m, bool online) {
  Buf b;
  Apod a;
  bool have = cacheLoad("apod.xml", b) && apod::parse((const char*)b.data, b.len, a);
  if (online && (!have || apod::due(a, m.now))) {
    uint32_t t0 = millis();
    Apod fresh;
    if (httpGetUntil(APOD_FEED_URL, b, "</item>", 256 * 1024) && apod::parse((const char*)b.data, b.len, fresh)) {
      LOG("  apod: %u bytes in %u ms: %s\n", (unsigned)b.len, (unsigned)(millis() - t0), fresh.title.c_str());
      cacheStore("apod.xml", b);
      a = fresh;
      have = true;
    } else {
      LOG("  apod: feed failed\n");
      if (have) m.status = "Daten alt";
    }
  }
  m.apodOk = have;
  m.apod = a;
}

// Only reuse the picture of this exact story/day. A failed download or decode gets a smaller variant.
static void loadPicture(Model& m, bool online) {
  const char* name = m.apodMode ? "apod.img" : "srf.img";
  auto pictureUrl = [&](bool small) {
    if (!m.apodMode) return news::imageUrl(m.news.imageId, small ? 320 : 480);
    const int scale = small ? 1 : 2;
    return apod::imageUrl(m.apod, scale * layout::APOD_W, scale * layout::APOD_H);
  };
  const std::string url = pictureUrl(false);
  if (url.empty()) return;
  Buf img;
  if (cacheLoad(name, img, url.c_str()) && image::decode(img.data, img.len, m.photo)) {
    LOG("  %s: cached %dx%d\n", name, m.photo.w, m.photo.h);
    return;
  }
  if (!online) return;
  for (const auto& src : {url, pictureUrl(true)}) {
    if (!httpGet(src.c_str(), img, m.apodMode ? 1536 * 1024 : 256 * 1024)) continue;
    if (image::decode(img.data, img.len, m.photo)) {
      LOG("  %s: %u bytes, %dx%d\n", name, (unsigned)img.len, m.photo.w, m.photo.h);
      cacheStore(name, img, url.c_str());
      return;
    }
    LOG("  %s: cannot decode %u bytes\n", name, (unsigned)img.len);
  }
  LOG("  %s: no usable picture\n", name);
}

// slowly changing values are fetched again only after `hours` (kept in RTC memory across deep sleep)
static bool due(time_t now, time_t at, int hours) { return at == 0 || now < at || now - at >= (time_t)hours * 3600; }

// ---------------------------------------------------------------- main
void setup() {
  Serial.begin(115200);
  gpio_hold_dis((gpio_num_t)LED_PIN);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);  // off; lit only as feedback after a button press
  if (g_rtcLayout != RTC_LAYOUT) resetRtcState();
  g_boots++;

  esp_timer_handle_t wd;
  esp_timer_create_args_t wa = {};
  wa.callback = watchdogFired;
  wa.name = "wd";
  esp_timer_create(&wa, &wd);
  esp_timer_start_once(wd, 180ULL * 1000000ULL);

  uint32_t cause = esp_sleep_get_wakeup_causes();
  const bool homeCheck = g_homeCheck && (cause & BIT(ESP_SLEEP_WAKEUP_TIMER));
  g_homeCheck = false;  // whatever happens now, the next wake-up is a full one unless planned again
  int move = NEWS_NEXT, key = -1;
  bool pause = false;    // a button held for LONG_PRESS_MS
  bool dismiss = false;  // the right button while the ventilation coach was on the panel
  if (cause & BIT(ESP_SLEEP_WAKEUP_EXT1)) {
    digitalWrite(LED_PIN, LOW);
    uint64_t st = esp_sleep_get_ext1_wakeup_status();
    move = NEWS_FORWARD;
    key = (st & (1ULL << KEY_LEFT)) ? KEY_LEFT : (st & (1ULL << KEY_MIDDLE)) ? KEY_MIDDLE : KEY_RIGHT;
    pause = longPress(key);
    if (!pause && key == KEY_RIGHT && g_airOnScreen) { dismiss = true; move = NEWS_STAY; }
    if (!pause && key == KEY_LEFT) chooseApod(!apodChosen());  // SRF <-> NASA, back at SRF a new story
  }
  LOG("\n== eink-dashboard %lu (%s)%s, boot %u, wake causes 0x%x, PSRAM %u KB free\n", (unsigned long)FW_VERSION,
      FW_GIT, otaPendingVerify() ? " new, not confirmed yet" : "", (unsigned)g_boots, (unsigned)cause,
      (unsigned)(ESP.getFreePsram() / 1024));

  setenv("TZ", TZ_INFO, 1);
  tzset();
  LittleFS.begin(true);
  dither::method = (dither::Method)DITHER_METHOD;

  Model m;
  m.apodMode = apodChosen();
  m.fuelLabel = FUEL_LABEL;
  m.fuelStation = FUEL_STATION;
  m.fuelDetourKm = FUEL_DETOUR_KM;
  m.fuelL100km = FUEL_L100KM;
  m.fuelFillLitres = FUEL_FILL_LITRES;
  float volts = 0;
  m.batteryPct = batteryPercent(volts);
  readClimate(m.indoorTemp, m.indoorHum);
  LOG("battery %.2f V (%d%%), indoor %.1f C / %.0f %%\n", volts, m.batteryPct, m.indoorTemp, m.indoorHum);

  uint8_t* px = (uint8_t*)ps_malloc(Canvas::W * Canvas::H);
  if (!px) {
    LOG("no memory for the frame\n");
    sleepFor(RETRY_MINUTES * 60);
  }
  Canvas canvas(px);

  // ---- screen care
  if (pause) {  // long press: clear the screen and sleep until the next button press
    LOG("long press: pause with a cleared screen\n");
    for (int i = 0; i < 3; i++) { digitalWrite(LED_PIN, HIGH); delay(150); digitalWrite(LED_PIN, LOW); delay(150); }
    layout::renderNotice(canvas, "Pause",
                         "Das Bild ist gelöscht, damit sich nichts einbrennt. Eine Taste drücken, um wieder zu starten.");
    showOnPanel(px);
    uint32_t t0 = millis();  // a still pressed button would wake the chip at once
    while (digitalRead(key) == LOW && millis() - t0 < 10000) delay(20);
    sleepFor(0);
  }
  // battery almost empty: replace the dashboard before the device dies with it on screen, then
  // only look at the battery every 2 h (no panel refresh) until it is charged again
  if (m.batteryPct >= 0 && m.batteryPct <= (g_emptyShown ? BATTERY_EMPTY_PCT + 3 : BATTERY_EMPTY_PCT)) {
    if (!g_emptyShown) {
      layout::renderNotice(canvas, "Akku leer",
                           "Bitte aufladen. Das Bild ist gelöscht, damit sich nichts einbrennt. "
                           "Nach dem Laden startet das Display von selbst (oder sofort mit einer Taste).");
      g_emptyShown = showOnPanel(px);
    }
    sleepFor(2 * 3600);
  }
  g_emptyShown = false;

  bool online = connectWifi();
  bool timeOk = online ? syncTime() : time(nullptr) > 1735689600;
  const size_t people = PEOPLE.size();
  std::string home(people + 1, '?');  // the last letter is the guest
  if (online && !PEOPLE.empty()) {
    Buf b;
    uint32_t t0 = millis();
    if (otaServerGet("presence", b, 4096)) home = home::parse((const char*)b.data, b.len, people);
    LOG("  home: %s in %u ms\n", home.c_str(), (unsigned)(millis() - t0));
  }
  const bool party = home::allArrived(g_home, home, people);
  if (homeCheck) {  // between two refreshes: only a real change is worth a redraw, with the same story
    const std::string seen = home.substr(0, people);  // the guest alone changes nothing on the dashboard
    if (!party && (seen == std::string(g_home).substr(0, people) || seen.find_first_not_of('?') == std::string::npos))
      sleepUntilNext();
    move = NEWS_STAY;
  }
  if (online) g_failures = 0;
  else g_failures++;
  // without a clock (after a power loss: no NTP answer) nothing can be shown; without Wi-Fi the
  // first two tries are retried soon, from the third on the cached data is shown
  if (!timeOk || (!online && g_failures < 3)) {
    // also redraw at least once a day so no image stands for days (screen care)
    if (g_failures == 3 || g_boots == 1 || g_quietS >= 20 * 3600) {
      if (online)
        layout::renderMessage(canvas, "Keine Uhrzeit",
                              "Das Display ist im WLAN, erreicht aber keinen Zeitserver (NTP). "
                              "Es versucht es alle paar Minuten erneut. Taste rechts = sofort neu versuchen.");
      else
        layout::renderMessage(canvas, "Keine WLAN-Verbindung",
                              "Das Display konnte sich nicht mit dem WLAN \"" WIFI_SSID "\" verbinden. "
                              "Es versucht es alle paar Minuten erneut. Taste rechts = sofort neu versuchen.");
      showOnPanel(px);
    }
    sleepFor(RETRY_MINUTES * 60);
  }
  if (!online) m.status = "offline";

  // ---- update: a newer release is installed and started right away (it then draws the dashboard)
  OtaResult ota = online ? otaCheckAndInstall(m.batteryPct, g_lastFrame) : OTA_ERROR;
  if (ota == OTA_INSTALLED) {
    LOG("restarting into the new firmware\n");
    Serial.flush();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    free(px);
    ESP.restart();
  }

  m.now = time(nullptr);
  const uint32_t nowMs = millis();
  m.people = PEOPLE;
  for (size_t i = 0; i < people; i++) m.people[i].state = home[i];
  m.guest = GUEST;
  m.guest.state = home[people];
  m.party = party;                // until the next refresh
  if (m.party) move = NEWS_STAY;  // covers the dashboard: no story is used up unseen

  // indoor humidity history for the coach (kept across deep sleep): the earlier values, then this one
  for (int i = 0; i < g_rhN; i++) m.rhHistory.push_back({(time_t)g_rhT[i], (float)g_rhV[i]});
  if (!isnan(m.indoorHum) && m.now > 1735689600) {
    if (g_rhN == RH_HISTORY) {
      memmove(g_rhT, g_rhT + 1, sizeof(g_rhT[0]) * (RH_HISTORY - 1));
      memmove(g_rhV, g_rhV + 1, sizeof(g_rhV[0]) * (RH_HISTORY - 1));
      g_rhN--;
    }
    g_rhT[g_rhN] = (uint32_t)m.now;
    g_rhV[g_rhN++] = (uint8_t)lroundf(m.indoorHum);
  }

  // ---- downloads (falls back to cached copies; "Daten alt" when online but a download failed)
  netDeadline(100000);  // the watchdog fires at 180 s: leave time for rendering and the panel
  // someone came or left: the data of the last refresh is still good, only the people are new
  const bool reuse = homeCheck && m.now >= g_dataAt && m.now - g_dataAt < REFRESH_MINUTES * 60;
  netPreferCache(reuse);
  Buf b;
  bool cached;
  auto stale = [&](bool c) { if (c && online) m.status = "Daten alt"; };
  bool weatherNow = fetchCached("weather.json", weather::url(PLACE_LAT, PLACE_LON).c_str(), b, cached,
                                [&](const Buf& x) { return weather::parse((const char*)x.data, x.len, m.weather); });
  weatherNow = weatherNow && !cached;  // only a fresh download tells what it is like outside now
  weather::dropPastDays(m.weather, m.now);
  stale(cached);

  time_t from = tu::localMidnight(tu::localDay(m.now));
  if (fetchCached("cal.ics", ICS_URL, b, cached,
                  [](const Buf& x) { return strstr((const char*)x.data, "END:VCALENDAR") != nullptr; })) {
    m.events = ics::parse((const char*)b.data, b.len, from, from + CAL_DAYS * 86400);
    m.calOk = true;
    LOG("  calendar: %u occurrences in the next %d days\n", (unsigned)m.events.size(), CAL_DAYS);
  }
  stale(cached);

  // ---- ventilation coach: big over the dashboard whenever there is advice, but at most twice in a
  // row, then AIR_PAUSE_HOURS only the small hint in the status line; the right button hides it.
  // Only with current outdoor values: with cached weather it stays as it was.
  if (dismiss) { g_airShows = 0; g_airPauseUntil = m.now + AIR_PAUSE_HOURS * 3600; }
  if (weatherNow) {
    const Weather& w = m.weather;
    m.air = air::advise(m.indoorTemp, m.indoorHum, w.temp, w.humidity, w.wind, w.precip, AIR_FRSI,
                        (AirAdvice::Kind)g_airKind, air::outdoorMean24(w, m.now));
    bool active = m.air.kind != AirAdvice::NONE;
    if (!active) { g_airShows = 0; g_airPauseUntil = 0; }
    m.airOverlay = active && !m.party && !m.air.tail && m.now >= g_airPauseUntil;  // only the small hint in the tail
    if (m.airOverlay && !homeCheck && ++g_airShows >= 2) { g_airShows = 0; g_airPauseUntil = m.now + AIR_PAUSE_HOURS * 3600; }
    g_airKind = m.air.kind;
    if (active)
      LOG("  air: %s%s, in %.1f C %.0f %% (%.1f g), out %.1f C %.0f %% (%.1f g), wall %.1f C %.0f %%, %s\n",
          m.air.kind == AirAdvice::DRY ? "dry out" : "cool down", m.air.urgent ? " (urgent)" : "", m.air.tIn,
          m.air.rhIn, m.air.ahIn, m.air.tOut, m.air.rhOut, m.air.ahOut, m.air.tWall, m.air.rhWall,
          m.airOverlay ? "big" : dismiss ? "hidden" : m.air.tail ? "hint (tail)" : "hint");
  }

  // ---- news or NASA's picture: not while the coach covers the dashboard, so no story is used up unseen
  if (!m.airOverlay && m.apodMode) loadApod(m, online);
  if (!m.airOverlay && !m.apodMode) {
    std::vector<std::vector<NewsItem>> feeds;
    auto feed = [&](const Buf& x) {
      std::vector<NewsItem> items = news::parseRss((const char*)x.data, x.len);
      if (items.empty()) return false;
      feeds.push_back(std::move(items));
      return true;
    };
    fetchCached("news.xml", NEWS_RSS_URL, b, cached, feed);
    stale(cached);
    if (strlen(NEWS_RSS_URL2)) {
      fetchCached("news2.xml", NEWS_RSS_URL2, b, cached, feed);
      stale(cached);
    }
    std::vector<NewsItem> pool = news::rank(feeds, m.now, NEWS_MAX_AGE_HOURS, NEWS_POOL);
    chooseStory(feeds, pool, move, m);
  }
  if (!reuse) g_dataAt = online && m.status.empty() && !m.airOverlay ? m.now : 0;  // the coach skips the news
  // Give the picture priority over the large, infrequently updated fuel page.
  b.clear();
  if (m.newsOk || m.apodOk) loadPicture(m, online);
  // fuel: station price and Swiss average
  if (online && due(m.now, g_fuelAt, FUEL_REFRESH_HOURS)) {
    uint32_t t0 = millis();
    if (httpGet(FUEL_URL, b, 512 * 1024)) {
      float p = fuel::parse((const char*)b.data, b.len, FUEL_MATCH);
      LOG("  fuel: %u bytes in %u ms, %s %.3f\n", (unsigned)b.len, (unsigned)(millis() - t0), FUEL_MATCH, p);
      if (!isnan(p)) { g_fuel = p; g_fuelAt = m.now; }
    } else {
      LOG("  fuel: download failed\n");
    }
  }
  if (online && due(m.now, g_fuelAvgAt, FUEL_AVG_REFRESH_HOURS)) {
    uint32_t t0 = millis();
    if (httpGet(FUEL_AVG_URL, b, 2 * 1024 * 1024)) {
      time_t day = 0;
      float p = fuel::parseTcsAverage((const char*)b.data, b.len, FUEL_MATCH, &day);
      char d[16] = "-";
      struct tm lt;
      if (day && localtime_r(&day, &lt)) strftime(d, sizeof d, "%d.%m.%Y", &lt);
      LOG("  fuel average: %u bytes in %u ms, %.2f from %s\n", (unsigned)b.len, (unsigned)(millis() - t0), p, d);
      if (!isnan(p)) { g_fuelAvg = p; g_fuelAvgDate = day; g_fuelAvgAt = m.now; }
    } else {
      LOG("  fuel average: download failed\n");
    }
  }
  if (g_fuelAt && m.now - g_fuelAt < FUEL_MAX_AGE_HOURS * 3600) m.fuelPrice = g_fuel;
  if (g_fuelAvgDate && m.now - g_fuelAvgDate < FUEL_AVG_MAX_AGE_DAYS * 86400) m.fuelAvg = g_fuelAvg;
  b.clear();
  // after deep sleep syncTime() takes the RTC's time; NTP has normally answered during the downloads
  if (online && !reuse) {
    // (the status reads COMPLETED only once, then it goes back to RESET: read it once per try)
    uint32_t t0 = millis();
    sntp_sync_status_t st;
    while ((st = sntp_get_sync_status()) != SNTP_SYNC_STATUS_COMPLETED && millis() - t0 < 3000) delay(100);
    bool synced = st == SNTP_SYNC_STATUS_COMPLETED;
    time_t woke = time(nullptr) - (time_t)((millis() - nowMs) / 1000);  // the wake-up, on the corrected clock
    if (!synced) LOG("  clock: no NTP answer, RTC time\n");
    else if (woke != m.now) LOG("  clock: RTC was %+lld s off\n", (long long)(m.now - woke));
    m.now = woke;
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  // ---- render + show
  uint32_t t0 = millis();
  layout::render(canvas, m);
  const int pictureWidth = m.photo.w;
  image::release(m.photo);
  LOG("rendered in %u ms\n", (unsigned)(millis() - t0));
  const bool shown = showOnPanel(px);
  g_airOnScreen = shown && m.airOverlay;
  if (shown) strlcpy(g_home, home.c_str(), sizeof g_home);
  snprintf(g_lastFrame, sizeof g_lastFrame, "%s-%d", !shown ? "panel-error" : m.party ? "party" : m.airOverlay ? "overlay" :
           m.apodMode ? "apod" : "srf", pictureWidth);
  free(px);
  // a new firmware stays only once it has been online, reached the update server (so it can still be
  // replaced) and drawn the dashboard; otherwise the next wake-up starts the previous one again
  if (shown && (ota == OTA_CURRENT || ota == OTA_HELD)) otaConfirm();
  else if (otaPendingVerify()) LOG("ota: new firmware not confirmed (server or panel failed)\n");

  esp_timer_stop(wd);
  sleepUntilNext();
}

void loop() {}
