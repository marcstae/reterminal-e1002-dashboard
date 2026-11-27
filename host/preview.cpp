// Desktop preview: runs the exact firmware rendering code on downloaded data and
// writes PNGs (native palette + realistic panel look).
//
//   preview pick  <datadir> <rotation>            -> prints image URL of the chosen story
//   preview render <datadir> <out-prefix> <rotation> [now-epoch]
//   preview icons <out.png>                       -> sheet of all weather icons
//   preview ics <file.ics> <from> <to>            -> expanded events (used by tests/test_ics.py)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>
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
  if (argc < 3) { fprintf(stderr, "usage: see source\n"); return 2; }
  std::string mode = argv[1], dir = argv[2];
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

  std::string rss;
  std::vector<NewsItem> items;
  if (readFile(dir + "/news.xml", rss)) items = news::parseRss(rss.data(), rss.size());
  int rotation = atoi(mode == "pick" ? argv[3] : (argc > 4 ? argv[4] : "0"));
  int pick = -1;
  if (!items.empty()) {
    int n = (int)items.size() < NEWS_ROTATE ? (int)items.size() : NEWS_ROTATE;
    pick = rotation % n;
  }
  if (mode == "pick") {
    if (pick >= 0 && !items[pick].imageId.empty()) printf("%s\n", news::imageUrl(items[pick].imageId).c_str());
    return 0;
  }

  Model m;
  m.fuelLabel = FUEL_LABEL;
  m.now = argc > 5 ? (time_t)atoll(argv[5]) : time(nullptr);

  std::string ics, wj, jpg, fuelHtml;
  if (readFile(dir + "/cal.ics", ics)) {
    time_t from = tu::localMidnight(tu::localDay(m.now));
    m.events = ics::parse(ics.data(), ics.size(), from, from + CAL_DAYS * 86400);
    m.calOk = true;
  }
  if (readFile(dir + "/weather.json", wj)) weather::parse(wj.data(), wj.size(), m.weather);
  if (readFile(dir + "/fuel.html", fuelHtml)) m.fuelPrice = fuel::parse(fuelHtml.data(), fuelHtml.size(), FUEL_MATCH);
  if (pick >= 0) {
    m.newsOk = true;
    m.news = items[pick];
    m.moreHeadlines = news::nextHeadlines(items, pick, NEWS_ROTATE, 3);
  }
  if (readFile(dir + "/photo.jpg", jpg))
    image::decodeJpeg((const uint8_t*)jpg.data(), jpg.size(), m.photo);
  m.indoorTemp = 21.6f;  // the device fills these from its sensors
  m.indoorHum = 46;
  m.batteryPct = 87;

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
  printf("fuel: %.3f\n", m.fuelPrice);
  if (pick >= 0) printf("news[%d]: %s | %s | img=%s\n", pick, m.news.kicker.c_str(), m.news.title.c_str(), m.news.imageId.c_str());
  image::release(m.photo);
  return 0;
}
