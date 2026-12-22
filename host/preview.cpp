// Desktop preview: runs the exact firmware rendering code on downloaded data and
// writes PNGs (native palette + realistic panel look).
//
//   preview pick  <datadir> <refresh> [now-epoch]   -> prints image URL of the chosen story
//   preview render <datadir> <out-prefix> <refresh> [now-epoch]
//     <refresh> = 0, 1, 2 ...: the story of that many refreshes (every 30 min up to now) after a fresh start
//   preview day <datadir> [now-epoch]           -> which story every refresh of that day shows
//   preview icons <out.png>                       -> sheet of all weather icons
//   preview ics <file.ics> <from> <to>            -> expanded events (used by tests/test_ics.py)
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>
#include "../firmware/eink_dashboard/src/core/air.h"
#include "../firmware/eink_dashboard/src/core/apod.h"
#include "../firmware/eink_dashboard/src/core/canvas.h"
#include "../firmware/eink_dashboard/src/core/dither.h"
#include "../firmware/eink_dashboard/src/core/fuel.h"
#include "../firmware/eink_dashboard/src/core/ics.h"
#include "../firmware/eink_dashboard/src/core/image.h"
#include "../firmware/eink_dashboard/src/core/layout.h"
#include "../firmware/eink_dashboard/src/core/news.h"
#include "../firmware/eink_dashboard/src/core/text.h"
#include "../firmware/eink_dashboard/src/core/timeutil.h"
#include "../firmware/eink_dashboard/src/core/weather.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "../firmware/eink_dashboard/config.h"

static bool readFile(const std::string& p, std::string& out) {
  FILE* f = fopen(p.c_str(), "rb");
  if (!f) return false;
  char buf[65536];
  size_t n;
  out.clear();
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  fclose(f);
  return true;
}

int main(int argc, char** argv) {
  setenv("TZ", TZ_INFO, 1);
  tzset();
  dither::method = (dither::Method)DITHER_METHOD;  // DITHER=linear|epd overrides config.h
  if (const char* d = getenv("DITHER")) dither::method = strcmp(d, "epd") == 0 ? dither::EPDOPTIMIZE : dither::LINEAR_SIERRA;
  if (argc < 3) { fprintf(stderr, "usage: see source\n"); return 2; }
  std::string mode = argv[1], dir = argv[2];
  if (mode == "swatches") {  // solid colours dithered side by side: preview swatches <out.png> linear|epd r,g,b ...
    dither::method = argc > 3 && strcmp(argv[3], "epd") == 0 ? dither::EPDOPTIMIZE : dither::LINEAR_SIERRA;
    const int n = std::max(0, std::min(argc - 4, 6)), sw = 120, sh = 80;
    std::vector<uint8_t> px(Canvas::W * Canvas::H), rgb(sw * sh * 3);
    Canvas c(px.data());
    c.fill(C_WHITE);
    for (int k = 0; k < n; k++) {
      int r = 0, g = 0, b = 0;
      sscanf(argv[4 + k], "%d,%d,%d", &r, &g, &b);
      for (int i = 0; i < sw * sh; i++) { rgb[i * 3] = (uint8_t)r; rgb[i * 3 + 1] = (uint8_t)g; rgb[i * 3 + 2] = (uint8_t)b; }
      dither::photo(c, k * sw, 0, sw, sh, rgb.data(), sw, sh);
    }
    std::vector<uint8_t> look(std::max(1, n * sw) * sh * 3);
    for (int j = 0; j < sh; j++)
      for (int i = 0; i < n * sw; i++) dither::appearance(px[j * Canvas::W + i], &look[(j * n * sw + i) * 3]);
    stbi_write_png(dir.c_str(), std::max(1, n * sw), sh, 3, look.data(), std::max(1, n * sw) * 3);
    return 0;
  }
  if (mode == "icons") {  // icon sheet with the German descriptions: preview icons <out.png>
    std::vector<uint8_t> px(Canvas::W * Canvas::H);
    Canvas c(px.data());
    c.fill(C_WHITE);
    struct { int code; bool day; } list[] = {{0, 1}, {0, 0}, {1, 1}, {2, 1}, {2, 0}, {3, 1}, {45, 1}, {51, 1},
                                             {61, 1}, {65, 1}, {66, 1}, {71, 1}, {75, 1}, {80, 1}, {85, 1}, {95, 1}};
    for (int k = 0; k < 16; k++) {
      int cx = 50 + (k % 8) * 100, cy = 52 + (k / 8) * 150;
      layout::weatherIcon(c, list[k].code, list[k].day, cx, cy, 76);
      auto lines = text::wrap(u8g2_font_helvR08_tf, weather::describe(list[k].code, list[k].day), 94, 2);
      for (size_t l = 0; l < lines.size(); l++)
        text::drawCenter(c, u8g2_font_helvR08_tf, cx, cy + 58 + 13 * (int)l, lines[l], C_BLACK);
    }
    std::vector<uint8_t> look(Canvas::W * 300 * 3);
    for (int i = 0; i < Canvas::W * 300; i++) dither::appearance(px[i], &look[i * 3]);
    stbi_write_png(dir.c_str(), Canvas::W, 300, 3, look.data(), Canvas::W * 3);
    return 0;
  }

  if (mode == "ics") {  // ICS expansion for the tests: preview ics <file.ics> <from-epoch> <to-epoch>
    std::string ics;
    if (argc < 5 || !readFile(dir, ics)) return 2;
    for (auto& e : ics::parse(ics.data(), ics.size(), (time_t)atoll(argv[3]), (time_t)atoll(argv[4])))
      printf("%lld\t%lld\t%d\t%s\n", (long long)e.start, (long long)e.end, e.allDay ? 1 : 0, e.title.c_str());
    return 0;
  }

  // news: same ranking and selection as the firmware, `refresh` picks after a fresh start
  bool pickMode = mode == "pick", dayMode = mode == "day";
  int refresh = atoi(pickMode ? argv[3] : (argc > 4 ? argv[4] : "0"));
  const char* nowArg = dayMode ? (argc > 3 ? argv[3] : nullptr)
                       : pickMode ? (argc > 4 ? argv[4] : nullptr) : (argc > 5 ? argv[5] : nullptr);
  time_t now = nowArg ? (time_t)atoll(nowArg) : time(nullptr);
  std::vector<std::vector<NewsItem>> feeds;
  for (const char* f : {"/news.xml", "/news2.xml"}) {
    std::string rss;
    if (readFile(dir + f, rss)) feeds.push_back(news::parseRss(rss.data(), rss.size()));
  }
  std::vector<NewsItem> pool = news::rank(feeds, now, NEWS_MAX_AGE_HOURS, NEWS_POOL);
  static const news::Window LOOK[] = NEWS_LOOK_TIMES;
  const int nLook = sizeof LOOK / sizeof LOOK[0];
  std::vector<uint32_t> hist;
  int pick = -1;
  if (dayMode) {  // the refreshes of one day as the firmware schedules them: 00:00, then 06:00 ... 22:30
    time_t day0 = tu::localMidnight(tu::localDay(now));
    std::vector<time_t> times = {day0};
    for (int h = NIGHT_TO_HOUR * 2; h < NIGHT_FROM_HOUR * 2; h++) times.push_back(day0 + h * 1800);
    for (time_t t : times) {
      bool look = news::inWindows(t, LOOK, nLook);
      int i = news::choose(pool, hist, look, NEWS_TOP);
      if (i < 0) break;
      hist.push_back(news::storyId(pool[i]));
      printf("%s  %-10s Rang %2d  %s\n", tu::hhmm(t).c_str(), look ? "Hauptzeit" : "dazwischen", i + 1,
             pool[i].title.c_str());
    }
    return 0;
  }
  for (int k = 0; k <= refresh && !pool.empty(); k++) {
    time_t t = now - (time_t)(refresh - k) * 1800;
    pick = news::choose(pool, hist, news::inWindows(t, LOOK, nLook), NEWS_TOP);
    hist.push_back(news::storyId(pool[pick]));
  }
  if (pickMode) {
    if (pick >= 0 && !pool[pick].imageId.empty()) printf("%s\n", news::imageUrl(pool[pick].imageId).c_str());
    return 0;
  }

  Model m;
  m.fuelLabel = FUEL_LABEL;
  m.fuelStation = FUEL_STATION;
  m.fuelDetourKm = FUEL_DETOUR_KM;
  m.fuelL100km = FUEL_L100KM;
  m.fuelFillLitres = FUEL_FILL_LITRES;
  m.now = now;

  std::string ics, wj, jpg, fuelHtml, avgHtml;
  if (readFile(dir + "/cal.ics", ics)) {
    time_t from = tu::localMidnight(tu::localDay(m.now));
    m.events = ics::parse(ics.data(), ics.size(), from, from + CAL_DAYS * 86400);
    m.calOk = true;
  }
  if (readFile(dir + "/weather.json", wj)) weather::parse(wj.data(), wj.size(), m.weather);
  if (readFile(dir + "/fuel.html", fuelHtml)) m.fuelPrice = fuel::parse(fuelHtml.data(), fuelHtml.size(), FUEL_MATCH);
  if (readFile(dir + "/fuel_avg.html", avgHtml)) {
    time_t day = 0;
    float avg = fuel::parseTcsAverage(avgHtml.data(), avgHtml.size(), FUEL_MATCH, &day);
    if (day && m.now - day < FUEL_AVG_MAX_AGE_DAYS * 86400) m.fuelAvg = avg;
  }
  if (pick >= 0) {
    m.newsOk = true;
    m.news = pool[pick];
  }
  // APOD=1: the news tile shows NASA's picture of the day (apod.xml + apod.jpg) instead of SRF
  m.apodMode = getenv("APOD") != nullptr;
  if (m.apodMode) {
    std::string xml;
    m.apodOk = readFile(dir + "/apod.xml", xml) && apod::parse(xml.data(), xml.size(), m.apod);
    if (m.apodOk && readFile(dir + "/apod.jpg", jpg)) image::decode((const uint8_t*)jpg.data(), jpg.size(), m.photo);
  } else if (readFile(dir + "/photo.jpg", jpg)) {
    image::decode((const uint8_t*)jpg.data(), jpg.size(), m.photo);
  }
  m.indoorTemp = 21.6f;  // the device fills these from its sensors
  m.indoorHum = 46;
  m.batteryPct = 87;
  m.people = {{"Anna", 'w', 'h'}, {"Ben", 'm', 'h'}, {"Clara", 'w', 'a'}, {"David", 'm', 'h'}};  // made up
  m.party = getenv("PARTY") != nullptr;  // PARTY=1: everyone just got home
  if (m.party) for (auto& p : m.people) p.state = 'h';
  m.guest = {"Emil", 'm', getenv("BONUS") ? 'h' : 'a'};  // PARTY=1 BONUS=1: the guest is here, too
  // ventilation coach; scenarios: INDOOR="21.5,60" OUTDOOR="2,85" (temperature, humidity),
  // AIR_HINT=1 shows the small hint instead of the big overlay
  if (const char* s = getenv("INDOOR")) sscanf(s, "%f,%f", &m.indoorTemp, &m.indoorHum);
  if (const char* s = getenv("OUTDOOR")) {  // the hourly forecast moves along with the current value
    float t0 = m.weather.temp;
    sscanf(s, "%f,%f", &m.weather.temp, &m.weather.humidity);
    for (auto& h : m.weather.hours) h.temp += m.weather.temp - t0;
  }
  // AIR_TAIL=dry|cool: that advice was active at the previous refresh (hysteresis)
  const char* tailEnv = getenv("AIR_TAIL");
  AirAdvice::Kind prevKind = !tailEnv ? AirAdvice::NONE : strcmp(tailEnv, "cool") == 0 ? AirAdvice::COOL : AirAdvice::DRY;
  m.air = air::advise(m.indoorTemp, m.indoorHum, m.weather.temp, m.weather.humidity, m.weather.wind,
                      m.weather.precip, AIR_FRSI, prevKind, air::outdoorMean24(m.weather, m.now));
  m.airOverlay = m.air.kind != AirAdvice::NONE && !m.air.tail && !getenv("AIR_HINT");
  // a made-up humidity history for the preview: slowly rising to the current value
  for (int k = 24; k >= 1; k--)
    m.rhHistory.push_back({m.now - k * 1800, m.indoorHum - k * 0.45f + (k % 3) * 0.6f});

  std::vector<uint8_t> px(Canvas::W * Canvas::H);
  Canvas c(px.data());
  layout::render(c, m);

  std::vector<uint8_t> native(Canvas::W * Canvas::H * 3), look(Canvas::W * Canvas::H * 3);
  static const uint8_t PURE[6][3] = {{0, 0, 0}, {255, 255, 255}, {255, 255, 0}, {255, 0, 0}, {0, 0, 255}, {0, 160, 0}};
  for (int i = 0; i < Canvas::W * Canvas::H; i++) {
    memcpy(&native[i * 3], PURE[px[i] % 6], 3);
    dither::appearance(px[i], &look[i * 3]);
  }
  std::string out = argv[3];
  stbi_write_png((out + "_native.png").c_str(), Canvas::W, Canvas::H, 3, native.data(), Canvas::W * 3);
  stbi_write_png((out + "_look.png").c_str(), Canvas::W, Canvas::H, 3, look.data(), Canvas::W * 3);

  printf("weather ok=%d temp=%.1f code=%d hours=%zu days=%zu\n", m.weather.ok, m.weather.temp, m.weather.code,
         m.weather.hours.size(), m.weather.days.size());
  printf("events in window: %zu\n", m.events.size());
  for (auto& e : m.events) {
    char b[64];
    struct tm lt;
    localtime_r(&e.start, &lt);
    strftime(b, sizeof b, "%a %d.%m %H:%M", &lt);
    printf("  %s %s%s\n", b, e.allDay ? "[ganztags] " : "", e.title.c_str());
  }
  printf("fuel: %.3f, Swiss average %.2f\n", m.fuelPrice, m.fuelAvg);
  printf("top stories: %zu\n", pool.size());
  if (pick >= 0) printf("news[%d]: %s | %s | img=%s\n", pick, m.news.kicker.c_str(), m.news.title.c_str(), m.news.imageId.c_str());
  image::release(m.photo);
  return 0;
}
