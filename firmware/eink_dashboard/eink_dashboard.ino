// reTerminal E1002 (ESP32-S3, 7.3" E Ink Spectra 6) — Kalender / Wetter / SRF-News
//
// Cycle: wake -> Wi-Fi -> NTP -> download (HTTPS, certificate-checked) -> render ->
// full refresh -> deep sleep until the next :00/:30 (night pause 23-06, one refresh at 00:00).
// Buttons wake the device: right/middle = next story + refresh, left = previous story.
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
#include <Wire.h>
#include <driver/rtc_io.h>
#include <GxEPD2_EPD.h>
#include <epd7c/GxEPD2_730c_GDEP073E01.h>
#include <esp_sleep.h>
#include <esp_timer.h>

#include "config.h"
#include "secrets.h"
#include "net.h"
#include "src/core/canvas.h"
#include "src/core/fuel.h"
#include "src/core/ics.h"
#include "src/core/image.h"
#include "src/core/layout.h"
#include "src/core/news.h"
#include "src/core/timeutil.h"
#include "src/core/weather.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

// ---------------------------------------------------------------- pins (Seeed reTerminal E1002)
static const int EPD_SCK = 7, EPD_MOSI = 9, EPD_CS = 10, EPD_DC = 11, EPD_RST = 12, EPD_BUSY = 13;
static const int KEY_RIGHT = 3, KEY_MIDDLE = 4, KEY_LEFT = 5;
static const int LED_PIN = 6;  // active low
static const int I2C_SDA = 19, I2C_SCL = 20;
static const int BAT_ADC = 1, BAT_EN = 21;

// ---------------------------------------------------------------- state kept across deep sleep
RTC_DATA_ATTR int g_rotation = 0;
RTC_DATA_ATTR int g_failures = 0;
RTC_DATA_ATTR uint8_t g_bssid[6];
RTC_DATA_ATTR int32_t g_channel = 0;
RTC_DATA_ATTR uint32_t g_boots = 0;
RTC_DATA_ATTR float g_fuel = NAN;     // last fuel price and when it was fetched
RTC_DATA_ATTR time_t g_fuelAt = 0;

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
static void showOnPanel(const uint8_t* px) {
  static const uint8_t NATIVE[6] = {0x0, 0x1, 0x2, 0x3, 0x5, 0x6};  // black white yellow red blue green
  const size_t n = Canvas::W * Canvas::H / 2;
  uint8_t* packed = (uint8_t*)ps_malloc(n);
  if (!packed) { LOG("no memory for panel buffer\n"); return; }
  for (size_t i = 0; i < n; i++) packed[i] = (NATIVE[px[2 * i] % 6] << 4) | NATIVE[px[2 * i + 1] % 6];
  hspi.begin(EPD_SCK, -1, EPD_MOSI, -1);
  epd.selectSPI(hspi, SPISettings(4000000, MSBFIRST, SPI_MODE0));
  epd.init(115200, true, 10, false);  // 115200 = print busy timings
  uint32_t t0 = millis();
  epd.writeNative(packed, nullptr, 0, 0, Canvas::W, Canvas::H, true, false, false);
  epd.refresh(false);
  // GxEPD2 gives up after 20 s; Spectra 6 can take longer when cold -> wait for BUSY to release
  uint32_t tb = millis();
  while (digitalRead(EPD_BUSY) == LOW && millis() - tb < 45000) delay(50);
  epd.hibernate();
  free(packed);
  LOG("panel refreshed in %u ms\n", (unsigned)(millis() - t0));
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

static void sleepFor(uint64_t seconds) {
  if (seconds < 60) seconds = 60;
  if (seconds > 12 * 3600) seconds = 12 * 3600;
  LOG("sleeping %llu s\n", (unsigned long long)seconds);
  Serial.flush();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  digitalWrite(LED_PIN, HIGH);
  gpio_hold_en((gpio_num_t)LED_PIN);
  esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
  uint64_t mask = (1ULL << KEY_RIGHT) | (1ULL << KEY_MIDDLE) | (1ULL << KEY_LEFT);
  for (int p : {KEY_RIGHT, KEY_MIDDLE, KEY_LEFT}) {
    rtc_gpio_pullup_en((gpio_num_t)p);
    rtc_gpio_pulldown_dis((gpio_num_t)p);
  }
  esp_sleep_enable_ext1_wakeup(mask, ESP_EXT1_WAKEUP_ANY_LOW);
  esp_deep_sleep_start();
}

static void watchdogFired(void*) {  // never stay awake longer than ~3 minutes
  esp_sleep_enable_timer_wakeup(RETRY_MINUTES * 60 * 1000000ULL);
  esp_sleep_enable_ext1_wakeup((1ULL << KEY_RIGHT) | (1ULL << KEY_MIDDLE) | (1ULL << KEY_LEFT), ESP_EXT1_WAKEUP_ANY_LOW);
  esp_deep_sleep_start();
}

// ---------------------------------------------------------------- main
void setup() {
  Serial.begin(115200);
  gpio_hold_dis((gpio_num_t)LED_PIN);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);  // off; lit only as feedback after a button press
  g_boots++;

  esp_timer_handle_t wd;
  esp_timer_create_args_t wa = {};
  wa.callback = watchdogFired;
  wa.name = "wd";
  esp_timer_create(&wa, &wd);
  esp_timer_start_once(wd, 180ULL * 1000000ULL);

  uint32_t cause = esp_sleep_get_wakeup_causes();
  if (cause & BIT(ESP_SLEEP_WAKEUP_EXT1)) {
    digitalWrite(LED_PIN, LOW);
    uint64_t st = esp_sleep_get_ext1_wakeup_status();
    g_rotation += (st & (1ULL << KEY_LEFT)) ? -1 : 1;
  } else if (cause & BIT(ESP_SLEEP_WAKEUP_TIMER)) {
    g_rotation++;
  }
  if (g_rotation < 0) g_rotation += NEWS_ROTATE * 1000;
  LOG("\n== eink-dashboard boot %u, wake causes 0x%x, rotation %d, PSRAM %u KB free\n", (unsigned)g_boots,
      (unsigned)cause, g_rotation, (unsigned)(ESP.getFreePsram() / 1024));

  setenv("TZ", TZ_INFO, 1);
  tzset();
  LittleFS.begin(true);

  Model m;
  m.fuelLabel = FUEL_LABEL;
  float volts = 0;
  m.batteryPct = batteryPercent(volts);
  readClimate(m.indoorTemp, m.indoorHum);
  LOG("battery %.2f V (%d%%), indoor %.1f C / %.0f %%\n", volts, m.batteryPct, m.indoorTemp, m.indoorHum);

  uint8_t* px = (uint8_t*)ps_malloc(Canvas::W * Canvas::H);
  Canvas canvas(px);

  bool online = connectWifi();
  bool timeOk = online ? syncTime() : time(nullptr) > 1735689600;
  if (!online) {
    g_failures++;
    if (g_failures < 3 || !timeOk) {
      if (g_failures == 3 || g_boots == 1) {
        layout::renderMessage(canvas, "Keine WLAN-Verbindung",
                              "Das Display konnte sich nicht mit dem WLAN \"" WIFI_SSID "\" verbinden. "
                              "Es versucht es alle paar Minuten erneut. Taste rechts = sofort neu versuchen.");
        showOnPanel(px);
      }
      sleepFor(RETRY_MINUTES * 60);
    }
    m.status = "offline";
  } else {
    g_failures = 0;
  }
  m.now = time(nullptr);

  // ---- downloads (falls back to cached copies)
  Buf b;
  bool cached;
  if (fetchCached("weather.json", weather::url(PLACE_LAT, PLACE_LON).c_str(), b, cached))
    weather::parse((const char*)b.data, b.len, m.weather);
  if (cached) m.status = "Daten alt";

  time_t from = tu::localMidnight(tu::localDay(m.now));
  if (fetchCached("cal.ics", ICS_URL, b, cached)) {
    m.events = ics::parse((const char*)b.data, b.len, from, from + CAL_DAYS * 86400);
    m.calOk = true;
    LOG("  calendar: %u occurrences in the next %d days\n", (unsigned)m.events.size(), CAL_DAYS);
  }
  if (cached) m.status = "Daten alt";

  if (fetchCached("news.xml", NEWS_RSS_URL, b, cached)) {
    std::vector<NewsItem> items = news::parseRss((const char*)b.data, b.len);
    if (!items.empty()) {
      int n = (int)items.size() < NEWS_ROTATE ? (int)items.size() : NEWS_ROTATE;
      m.news = items[g_rotation % n];
      m.moreHeadlines = news::nextHeadlines(items, g_rotation % n, n, 3);
      m.newsOk = true;
      LOG("  news: %s\n", m.news.title.c_str());
    }
  }
  // fuel price: changes rarely, so only every FUEL_REFRESH_HOURS (kept in RTC memory across deep sleep)
  if (online && (g_fuelAt == 0 || m.now - g_fuelAt >= FUEL_REFRESH_HOURS * 3600 || m.now < g_fuelAt)) {
    uint32_t t0 = millis();
    if (httpGet(FUEL_URL, b, 512 * 1024)) {
      float p = fuel::parse((const char*)b.data, b.len, FUEL_MATCH);
      LOG("  fuel: %u bytes in %u ms, %s %.3f\n", (unsigned)b.len, (unsigned)(millis() - t0), FUEL_MATCH, p);
      if (!isnan(p)) { g_fuel = p; g_fuelAt = m.now; }
    } else {
      LOG("  fuel: download failed\n");
    }
  }
  if (g_fuelAt && m.now - g_fuelAt < FUEL_MAX_AGE_HOURS * 3600) m.fuelPrice = g_fuel;
  b.clear();
  if (m.newsOk && !m.news.imageId.empty() && online) {
    Buf img;
    if (httpGet(news::imageUrl(m.news.imageId).c_str(), img)) image::decodeJpeg(img.data, img.len, m.photo);
    img.clear();
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  // ---- render + show
  uint32_t t0 = millis();
  layout::render(canvas, m);
  image::release(m.photo);
  LOG("rendered in %u ms\n", (unsigned)(millis() - t0));
  showOnPanel(px);
  free(px);

  esp_timer_stop(wd);
  time_t now = time(nullptr);
  sleepFor((uint64_t)(nextWake(now) - now));
}

void loop() {}
