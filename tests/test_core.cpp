// Edge-case tests of the portable core: text, time, news ranking and selection, fuel parsers,
// the ventilation coach, and about 40 layout states rendered to PNGs. Run with tools/test_core.sh (ASan + UBSan).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fstream>
#include <string>
#include <vector>
#include "air.h"
#include "apod.h"
#include "canvas.h"
#include "dither.h"
#include "fuel.h"
#include "home.h"
#include "image.h"
#include "layout.h"
#include "news.h"
#include "panel.h"
#include "text.h"
#include "timeutil.h"
#include "weather.h"
#include "fonts.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static int fails = 0, checks = 0;
#define CHECK(cond, ...)                                    \
  do {                                                      \
    checks++;                                               \
    if (!(cond)) {                                          \
      fails++;                                              \
      printf("FAIL %s:%d: %s | ", __FILE__, __LINE__, #cond); \
      printf(__VA_ARGS__);                                  \
      printf("\n");                                         \
    }                                                       \
  } while (0)

static std::string rss(const std::vector<std::string>& items) {
  std::string s = "<rss><channel>";
  for (auto& i : items) s += "<item>" + i + "</item>";
  return s + "</channel></rss>";
}
static std::string item(const std::string& title, const std::string& link, const std::string& date = "",
                        const std::string& guid = "", const std::string& desc = "Lead.") {
  std::string s = "<title>" + title + "</title><link>" + link + "</link>";
  if (!date.empty()) s += "<pubDate>" + date + "</pubDate>";
  if (!guid.empty()) s += "<guid>" + guid + "</guid>";
  return s + "<description>" + desc + "</description>";
}

// ------------------------------------------------------------------ text
static void testText() {
  auto w = text::wrap(u8g2_font_fur11_tf, "Junge SVP schliesst Luzerner Mitglieder aus - die Hintergruende", 120, 9);
  for (auto& l : w) CHECK(l.rfind("- ", 0) != 0 && l != "-", "line starts with dash: '%s'", l.c_str());
  CHECK(text::wrap(u8g2_font_fur11_tf, "", 100, 3).empty(), "empty wrap");
  auto d = text::wrap(u8g2_font_fur11_tf, "- Anfang mit Strich", 100, 3);
  CHECK(!d.empty() && d[0].rfind("-", 0) == 0, "leading dash kept: %s", d.empty() ? "" : d[0].c_str());
  auto only = text::wrap(u8g2_font_fur11_tf, "-", 100, 3);
  CHECK(only.size() == 1 && only[0] == "-", "only dash");
  auto dd = text::wrap(u8g2_font_fur11_tf, "a - - b", 100, 3);
  CHECK(dd.size() == 1, "double dash glued: %zu", dd.size());
  auto one = text::wrap(u8g2_font_fur11_tf, "Donaudampfschifffahrtsgesellschaftskapitaensmuetze", 60, 2);
  CHECK(one.size() == 1 && text::width(u8g2_font_fur11_tf, one[0]) <= 60, "long word ellipsized");
  auto cut = text::wrap(u8g2_font_fur11_tf, "eins zwei drei vier fuenf sechs sieben acht neun zehn", 60, 2);
  CHECK(cut.size() == 2 && cut[1].find("...") != std::string::npos, "truncated with ...");
  CHECK(text::sanitize("A &amp; B &#8211; C \xF0\x9F\x98\x80 D") == "A & B - C D", "sanitize: '%s'",
        text::sanitize("A &amp; B &#8211; C \xF0\x9F\x98\x80 D").c_str());
  CHECK(text::ellipsize(u8g2_font_fur11_tf, "x", 0) == "...", "ellipsize zero width");
}

// ------------------------------------------------------------------ time
static void testTime() {
  CHECK(tu::isoWeek(tu::localMake(2026, 12, 31, 12, 0, 0)) == 53, "KW 2026-12-31 = %d", tu::isoWeek(tu::localMake(2026, 12, 31, 12, 0, 0)));
  CHECK(tu::isoWeek(tu::localMake(2027, 1, 3, 12, 0, 0)) == 53, "KW 2027-01-03");
  CHECK(tu::isoWeek(tu::localMake(2027, 1, 4, 12, 0, 0)) == 1, "KW 2027-01-04");
  CHECK(tu::isoWeek(tu::localMake(2026, 11, 27, 12, 0, 0)) == 48, "KW 2026-11-27");
  CHECK(tu::hhmm(tu::localMake(2026, 3, 29, 3, 30, 0)) == "03:30", "DST day hhmm %s", tu::hhmm(tu::localMake(2026, 3, 29, 3, 30, 0)).c_str());
}

// ------------------------------------------------------------------ news
static void testNews() {
  std::string feed = rss({item("Test", "/news/a", "", "", "&lt;img src=\"https://www.srf.ch/static/cms/images//320ws/b415b3.webp\" &gt;Lead."),
                          item("Test", "/news/b", "", "", "&lt;img src=\"/images/320ws/a/b.jpg\"&gt;")});
  auto images = news::parseRss(feed.data(), feed.size());
  CHECK(images.size() == 2 && images[0].lead == "Lead." && images[0].imageId == "b415b3" &&
        news::imageUrl(images[0].imageId) == "https://www.srf.ch/static/cms/images/480ws/b415b3.jpg" &&
        news::imageUrl(images[0].imageId, 320) == "https://www.srf.ch/static/cms/images/320ws/b415b3.jpg", "SRF feed image variants");
  CHECK(images.size() == 2 && news::imageUrl(images[1].imageId).empty(), "reject invalid image id");
  time_t now = tu::localMake(2026, 11, 27, 12, 0, 0);
  // pubDate parsing incl. offsets, kicker split, guid
  std::string doc = rss({item("Dach – Titel", "https://www.srf.ch/news/schweiz/a", "Fri, 27 Nov 2026 11:55:39 +0100", "urn:1"),
                         item("Ohne Dach", "https://www.srf.ch/news/schweiz/b", "Fri, 27 Nov 2026 10:55:39 GMT"),
                         item("Minus", "https://www.srf.ch/news/schweiz/c", "Thu, 26 Nov 2026 22:00:00 -0500"),
                         item("Kaputt", "https://www.srf.ch/news/schweiz/d", "gestern"),
                         item("", "https://www.srf.ch/news/schweiz/e")});
  auto it = news::parseRss(doc.data(), doc.size());
  CHECK(it.size() == 4, "items without title dropped: %zu", it.size());
  CHECK(it[0].kicker == "Dach" && it[0].title == "Titel", "kicker split '%s' '%s'", it[0].kicker.c_str(), it[0].title.c_str());
  CHECK(it[0].published == tu::utcMake(2026, 11, 27, 10, 55, 39), "+0100 -> %lld", (long long)it[0].published);
  CHECK(it[1].published == tu::utcMake(2026, 11, 27, 10, 55, 39), "GMT");
  CHECK(it[2].published == tu::utcMake(2026, 11, 27, 3, 0, 0), "-0500 -> %lld", (long long)it[2].published);
  CHECK(it[3].published == 0, "broken date -> 0");
  CHECK(news::storyId(it[0]) != news::storyId(it[1]), "ids differ");
  NewsItem g1 = it[0], g2 = it[0];
  g2.link = "https://other";
  CHECK(news::storyId(g1) == news::storyId(g2), "guid wins over link");

  // rank: /news/ filter, age, dedupe across feeds, RRF, pool limit
  auto mk = [&](const char* id, const char* link, time_t pub) { NewsItem n; n.title = id; n.link = link; n.guid = id; n.published = pub; return n; };
  std::vector<NewsItem> f1 = {mk("A", "/news/a", now - 3600), mk("B", "/news/b", now - 3600), mk("C", "/news/c", now - 50 * 3600),
                              mk("D", "/news/d", 0), mk("E", "/news/e", now - 1800)};
  std::vector<NewsItem> f2 = {mk("S", "/sport/s", now), mk("E", "/news/e", now - 1800), mk("A", "/news/a", now - 3600), mk("F", "/news/f", now),
                              mk("Q", "/news/gesellschaft/newsquiz-der-woche", now)};
  auto pool = news::rank({f1, f2}, now, 36, 24);
  std::string order;
  for (auto& n : pool) order += n.title;
  CHECK(order.find('S') == std::string::npos, "sport filtered: %s", order.c_str());
  CHECK(order.find('Q') == std::string::npos, "quiz filtered: %s", order.c_str());
  CHECK(order.find('C') == std::string::npos, "too old filtered: %s", order.c_str());
  CHECK(order.find('D') != std::string::npos, "no date counts as fresh: %s", order.c_str());
  CHECK(order.size() == 5, "dedupe: %s", order.c_str());
  CHECK(order[0] == 'A' || order[0] == 'E', "in both feeds ranks first: %s", order.c_str());
  CHECK(news::rank({f1, f2}, now, 36, 2).size() == 2, "pool limit");
  CHECK(news::rank({}, now, 36, 24).empty(), "no feeds");
  CHECK(news::rank({f1}, now, 0, 24).size() == 5, "maxAge 0 = any age");

  // choose
  std::vector<NewsItem> p;
  for (int i = 0; i < 24; i++) p.push_back(mk(strdup(std::to_string(i).c_str()), "/news/x", now));
  std::vector<uint32_t> h;
  CHECK(news::choose({}, h, true, 8) == -1, "empty pool");
  CHECK(news::choose(p, h, true, 8) == 0, "look: best");
  CHECK(news::choose(p, h, false, 8) == 8, "between: rank 9");
  for (int i = 0; i < 16; i++) h.push_back(news::storyId(p[i]));
  CHECK(news::choose(p, h, true, 8) == 0, "look, top16 all shown -> longest ago of top 8: %d", news::choose(p, h, true, 8));
  CHECK(news::choose(p, h, false, 8) == 16, "between: next new %d", news::choose(p, h, false, 8));
  for (int i = 16; i < 24; i++) h.push_back(news::storyId(p[i]));
  CHECK(news::choose(p, h, false, 8) == 8, "between all shown -> longest ago from 9: %d", news::choose(p, h, false, 8));
  std::vector<NewsItem> small(p.begin(), p.begin() + 5);
  std::vector<uint32_t> h2;
  CHECK(news::choose(small, h2, false, 8) == 0, "pool <= top, between: %d", news::choose(small, h2, false, 8));
  CHECK(news::choose(small, h2, true, 8) == 0, "pool <= top, look");
  for (int i = 0; i < 5; i++) h2.push_back(news::storyId(small[i]));
  CHECK(news::choose(small, h2, true, 8) == 0, "all shown, small pool -> oldest");
  h2.push_back(news::storyId(small[0]));
  CHECK(news::choose(small, h2, true, 8) == 1, "repeat order follows last showing: %d", news::choose(small, h2, true, 8));
  std::vector<NewsItem> one(p.begin(), p.begin() + 1);
  CHECK(news::choose(one, {news::storyId(one[0])}, false, 8) == 0, "single story");

  // inWindows
  news::Window W[] = {{630, 830}, {1130, 1300}, {1600, 2300}};
  auto at = [&](int h, int m) { return news::inWindows(tu::localMake(2026, 11, 27, h, m, 0), W, 3); };
  CHECK(!at(6, 0) && at(6, 30) && at(8, 0) && !at(8, 30), "morning window");
  CHECK(!at(11, 0) && at(11, 30) && at(12, 30) && !at(13, 0), "noon window");
  CHECK(at(16, 0) && at(22, 30) && !at(23, 0) && !at(0, 0), "evening window");
  CHECK(!news::inWindows(now, W, 0), "no windows");
}

// ------------------------------------------------------------------ fuel
static void testFuel() {
  float be = fuel::breakEvenLitres(1.75f, 1.83f, 13, 11.37f);
  CHECK(fabsf(be - 32.34f) < 0.05f, "break-even %f", be);
  CHECK(isinf(fuel::breakEvenLitres(1.83f, 1.83f, 13, 11.37f)), "equal price -> inf");
  CHECK(isinf(fuel::breakEvenLitres(1.90f, 1.83f, 13, 11.37f)), "dearer -> inf");
  CHECK(isnan(fuel::breakEvenLitres(NAN, 1.83f, 13, 11.37f)), "nan station");
  CHECK(isnan(fuel::breakEvenLitres(1.75f, NAN, 13, 11.37f)), "nan avg");
  CHECK(isnan(fuel::parse("", 0, "Bleifrei 95")), "empty html");
  CHECK(isnan(fuel::parse("Bleifrei 95", strlen("Bleifrei 95"), "Bleifrei 95")), "label at end");
  CHECK(isnan(fuel::parseTcsAverage("", 0, "Bleifrei 95", nullptr)), "tcs empty, null date");
  time_t d = 1;
  const char* t1 = "<p>24.11.2026</p><p>Bleifrei 95</p>";
  CHECK(isnan(fuel::parseTcsAverage(t1, strlen(t1), "Bleifrei 95", &d)) && d == 0, "tcs label at end");
  const char* t2 = "<p>31.02.2026</p><p>Bleifrei 95</p><p>9.99</p>";
  CHECK(isnan(fuel::parseTcsAverage(t2, strlen(t2), "Bleifrei 95", &d)), "implausible value");
  const char* unterminated = "<p>24.11.2026</p><p>Bleifrei 95</p><p>1.83";
  CHECK(fabsf(fuel::parseTcsAverage(unterminated, strlen(unterminated), "Bleifrei 95", &d) - 1.83f) < 1e-4f, "unterminated tag at end");
  const char* broken = "<p>24.11.2026</p><p>Bleifrei 95</p><p";
  CHECK(isnan(fuel::parseTcsAverage(broken, strlen(broken), "Bleifrei 95", &d)), "broken tag at end");
}

// ------------------------------------------------------------------ ventilation coach
static void testAir() {
  // absolute humidity (reference: 20 °C / 50 % = 8.65 g/m3, 0 °C / 100 % = 4.85 g/m3)
  CHECK(fabsf(air::absHumidity(20, 50) - 8.65f) < 0.1f, "AH 20/50 = %.2f", air::absHumidity(20, 50));
  CHECK(fabsf(air::absHumidity(0, 100) - 4.85f) < 0.1f, "AH 0/100 = %.2f", air::absHumidity(0, 100));
  CHECK(air::airingMinutes(-8, 0) == 4 && air::airingMinutes(2, 0) == 5 && air::airingMinutes(8, 0) == 8 &&
            air::airingMinutes(25, 0) == 20, "airing minutes");
  CHECK(air::airingMinutes(2, 30) < 5, "wind shortens airing");
  // winter in an old building: humid room, cold corner well over 80 % -> urgent
  AirAdvice a = air::advise(21.5f, 60, 2, 85, 5, 0, 0.60f, AirAdvice::NONE);
  CHECK(a.kind == AirAdvice::DRY && a.urgent, "winter 60 %% -> urgent dry (wall %.0f %%)", a.rhWall);
  CHECK(a.tWall > 2 && a.tWall < 21.5f, "wall between outside and inside: %.1f", a.tWall);
  // normal winter room (46 %): no advice, but a new building warns even later
  a = air::advise(21.6f, 46, 3, 85, 5, 0, 0.60f, AirAdvice::NONE);
  CHECK(a.kind == AirAdvice::NONE, "winter 46 %% -> nothing (wall %.0f %%)", a.rhWall);
  CHECK(air::advise(21.5f, 55, 2, 85, 5, 0, 0.60f, AirAdvice::NONE).kind == AirAdvice::DRY, "old building warns at 55 %%");
  CHECK(air::advise(21.5f, 55, 2, 85, 5, 0, 0.80f, AirAdvice::NONE).kind == AirAdvice::NONE, "good insulation: 55 %% ok");
  // humid but outside even more water (muggy summer day): airing does not help
  CHECK(air::advise(24, 65, 28, 70, 5, 0, 0.60f, AirAdvice::NONE).kind == AirAdvice::NONE, "muggy outside -> nothing");
  // hysteresis: 60 % starts nothing (61 % < 62), but keeps an active advice going (>= 58)
  CHECK(air::advise(22, 61, 15, 60, 5, 0, 0.95f, AirAdvice::NONE).kind == AirAdvice::NONE, "61 %% does not start");
  CHECK(air::advise(22, 61, 15, 60, 5, 0, 0.95f, AirAdvice::DRY).kind == AirAdvice::DRY, "61 %% keeps going");
  // summer heat
  a = air::advise(27.5f, 50, 21, 60, 5, 0, 0.60f, AirAdvice::NONE);
  CHECK(a.kind == AirAdvice::COOL && a.minutes == 0, "warm inside, cooler outside -> cool");
  CHECK(air::advise(27.5f, 50, 26, 50, 5, 0, 0.60f, AirAdvice::NONE).kind == AirAdvice::NONE, "only 1.5 deg cooler -> nothing");
  CHECK(air::advise(27.5f, 50, 26, 50, 5, 0, 0.60f, AirAdvice::COOL).kind == AirAdvice::COOL, "but keeps an active one");
  CHECK(air::advise(27.5f, 40, 22, 99, 5, 0, 0.60f, AirAdvice::NONE).kind == AirAdvice::NONE, "cooler but much muggier -> nothing");
  CHECK(air::advise(NAN, 50, 2, 85, 5, 0, 0.60f, AirAdvice::NONE).kind == AirAdvice::NONE, "no sensor -> nothing");
  CHECK(air::advise(21, 65, 2, 85, 5, 2.0f, 0.60f, AirAdvice::NONE).rain, "rain flag");
  // the case from the wall (1 Dec 2026): 22.7 deg / 52 % inside, 6 deg / 80 % outside, the corner at
  // about 77 %: under the start threshold. Kept on by the hysteresis only -> tail (small hint, no big one)
  a = air::advise(22.7f, 52, 6, 80, 3, 0, 0.60f, AirAdvice::DRY, 6);
  CHECK(a.kind == AirAdvice::DRY && a.tail, "77 %% corner, was active -> tail (wall %.0f %%)", a.rhWall);
  CHECK(air::advise(22.7f, 52, 6, 80, 3, 0, 0.60f, AirAdvice::NONE, 6).kind == AirAdvice::NONE, "77 %% corner does not start");
  CHECK(!air::advise(21.5f, 60, 2, 85, 5, 0, 0.60f, AirAdvice::DRY).tail, "above the start threshold: no tail");
  CHECK(air::advise(27.5f, 50, 26, 50, 5, 0, 0.60f, AirAdvice::COOL).tail, "cooling kept by hysteresis: tail");
  // the wall follows the day, not the cold morning hour: 0 deg now, but 5 deg on average
  float cold = air::advise(22.7f, 52, 0, 85, 3, 0, 0.60f, AirAdvice::NONE).rhWall;
  float mean = air::advise(22.7f, 52, 0, 85, 3, 0, 0.60f, AirAdvice::NONE, 5).rhWall;
  CHECK(mean < cold - 3, "24-h mean gives a warmer wall: %.0f %% instead of %.0f %%", mean, cold);
  Weather w;
  for (int i = 0; i < 30; i++) { WeatherHour h; h.t = 1000000 + i * 3600; h.temp = i < 24 ? 4 : 40; w.hours.push_back(h); }
  CHECK(fabsf(air::outdoorMean24(w, 1000000) - 4) < 0.01f, "no past hours: mean of the next 24 h: %.2f", air::outdoorMean24(w, 1000000));
  // with the past hours of the download: the wall follows the last 24 hours (cold front ahead: still warm)
  Weather wp;
  for (int i = -24; i < 24; i++) { WeatherHour h; h.t = 1000000 + i * 3600; h.temp = i <= 0 ? 10 : -6; wp.hours.push_back(h); }
  CHECK(fabsf(air::outdoorMean24(wp, 1000000 + 600) - 10) < 0.01f, "mean of the last 24 h: %.2f", air::outdoorMean24(wp, 1000000 + 600));
  // each kind keeps only itself going: an active cooling advice does not keep a drying one
  a = air::advise(25.5f, 59, 20, 50, 5, 0, 0.60f, AirAdvice::COOL);
  CHECK(a.kind == AirAdvice::COOL && a.tail, "cooling active, 59 %% -> still cooling (tail), not drying");
  CHECK(air::advise(25.5f, 59, 20, 50, 5, 0, 0.60f, AirAdvice::DRY).kind == AirAdvice::DRY, "drying active, 59 %% -> keeps drying");
  // an old cached download: days before today are dropped, days[0] is today
  Weather wd;
  time_t today = tu::localMidnight(tu::localDay(1795604420));
  for (int i = -2; i < 3; i++) { WeatherDay d; d.date = today + i * 86400; wd.days.push_back(d); }
  weather::dropPastDays(wd, 1795604420);
  CHECK(wd.days.size() == 3 && wd.days[0].date == today, "past days dropped: %zu left", wd.days.size());
  CHECK(isnan(air::outdoorMean24(Weather(), 1000000)), "no hours -> NAN");
}

// ------------------------------------------------------------------ who is home
static void testHome() {
  auto p = [](const std::string& s) { return home::parse(s.data(), s.size(), 4); };
  CHECK(p("{\"entity_id\":\"sensor.x\",\"state\":\"hha?\",\"attributes\":{}}") == "hha??", "states, no guest set up");
  CHECK(p("{\"state\":\"hhhh\",\"attributes\":{\"gast\":\"h\"}}") == "hhhhh", "guest is here");
  CHECK(p("{\"state\":\"hhhh\",\"attributes\":{\"gast\":\"a\"}}") == "hhhha", "guest is away");
  CHECK(p("{\"state\":\"hhhh\",\"attributes\":{\"gast\":\"home\"}}") == "hhhh?", "unusable guest");
  // anything else is unknown, never "away"
  for (const char* s : {"", "<html>502</html>", "{\"message\":\"Entity not found.\"}", "{\"state\":\"unavailable\"}",
                        "{\"state\":\"home\"}", "{\"state\":\"hha\"}", "{\"state\":\"hhaah\"}", "{\"state\":null}", "{\"state\":\"hh"})
    CHECK(p(s) == "?????", "unusable answer: %s", s);
  using Pairs = std::vector<std::pair<std::string, std::string>>;  // four people and the guest
  for (auto& s : Pairs{{"hhhaa", "hhhha"}, {"aaaa?", "hhhh?"}, {"hhhah", "hhhhh"}, {"hhhha", "hhhhh"}, {"hhhaa", "hhhhh"}, {"hhhah", "hhhha"}})
    CHECK(home::allArrived(s.first, s.second, 4), "party: %s -> %s", s.first.c_str(), s.second.c_str());
  for (auto& s : Pairs{{"hhhhh", "hhhhh"}, {"?????", "hhhhh"}, {"hhhh?", "hhhhh"}, {"", "hhhhh"}, {"aaaaa", "hhhah"}, {"hhhaa", "hhh?h"},
                       {"hhhhh", "hhhha"}, {"hhhha", "hhhha"}, {"hhhha", "hhhh?"}, {"hhhhh", "hhhah"}, {"", ""}})
    CHECK(!home::allArrived(s.first, s.second, 4), "no party: %s -> %s", s.first.c_str(), s.second.c_str());
  CHECK(!home::allArrived("a", "h", 0), "no people set up: no party for a guest alone");
  for (const char* s : {"aaaaa", "aaaa?", "aaaa"}) CHECK(home::nobody(s, 4), "nobody home: %s", s);
  for (const char* s : {"aahaa", "aaa?a", "????" "?", "aaaah", "hhhhh", "aaa", ""}) CHECK(!home::nobody(s, 4), "not surely empty: %s", s);
  CHECK(!home::nobody("a", 0), "no people set up: never empty");
}

// ------------------------------------------------------------------ layout under many models
static std::vector<uint8_t> g_px(Canvas::W * Canvas::H);
static int shot = 0;
static void render(const char* name, const Model& m, const char* dir) {
  Canvas c(g_px.data());
  layout::render(c, m);
  int bad = 0;
  for (int i = 0; i < Canvas::W * Canvas::H; i++) bad += g_px[i] >= 6;
  CHECK(bad == 0, "%s: %d pixels with an invalid colour", name, bad);
  std::vector<uint8_t> look(Canvas::W * Canvas::H * 3);
  for (int i = 0; i < Canvas::W * Canvas::H; i++) dither::appearance(g_px[i], &look[i * 3]);
  char p[512];
  snprintf(p, sizeof p, "%s/%02d_%s.png", dir, shot++, name);
  stbi_write_png(p, 800, 480, 3, look.data(), 800 * 3);
}

static Model base(time_t now) {
  Model m;
  m.now = now;
  m.weather.ok = true;
  m.weather.temp = 2.3f; m.weather.feels = -1.2f; m.weather.wind = 3; m.weather.code = 3; m.weather.isDay = true;
  int64_t day0 = tu::localDay(now);
  for (int d = 0; d < 6; d++) {
    WeatherDay wd;
    wd.date = tu::localMidnight(day0 + d);
    wd.code = d % 2 ? 61 : 2; wd.tmax = 3 + d; wd.tmin = -1 - d; wd.pop = d * 15;
    wd.sunrise = tu::localMake(2026, 11, 27 + d, 7, 48, 0); wd.sunset = tu::localMake(2026, 11, 27 + d, 16, 40, 0);
    m.weather.days.push_back(wd);
  }
  time_t h0 = now - now % 3600 - 3600;
  for (int i = 0; i < 37; i++) {
    WeatherHour h; h.t = h0 + i * 3600; h.temp = 2 + 3 * sinf(i / 4.0f); h.pop = (i * 7) % 100; h.precip = (i % 5) * 0.1f;
    struct tm lt; localtime_r(&h.t, &lt); h.isDay = lt.tm_hour >= 8 && lt.tm_hour < 17;
    m.weather.hours.push_back(h);
  }
  m.calOk = true;
  for (int i = 0; i < 6; i++) {
    CalEvent e; e.title = "Termin " + std::to_string(i); e.location = i % 2 ? "Ort" : "";
    e.start = now + i * 20 * 3600; e.end = e.start + 3600; m.events.push_back(e);
  }
  m.newsOk = true;
  m.news.kicker = "Dachzeile"; m.news.title = "Eine normale Schlagzeile mit ein paar Woertern";
  m.news.lead = "Ein Lead mit etwa hundertzwanzig Zeichen, so wie SRF sie schreibt, damit die Spalte realistisch gefuellt wird.";
  m.fuelPrice = 1.75f; m.fuelAvg = 1.83f; m.fuelDetourKm = 13; m.fuelL100km = 11.37f; m.fuelFillLitres = 50;
  m.indoorTemp = 21.6f; m.indoorHum = 46; m.batteryPct = 87;
  m.people = {{"Miriam", 'w', 'h'}, {"Peter", 'm', 'a'}, {"Jonas", 'm', 'h'}, {"Laura", 'w', '?'}};
  return m;
}

// epdoptimize port: solid inputs, out-of-gamut cyan, tiny sizes, both methods through dither::photo
static void testDither() {
  std::vector<uint8_t> px(Canvas::W * Canvas::H);
  Canvas c(px.data());
  auto count = [&](int w, int h, uint8_t col) {
    int n = 0;
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++) n += px[j * Canvas::W + i] == col;
    return n;
  };
  const int W = 64, H = 48;
  std::vector<uint8_t> img(W * H * 3);
  auto solid = [&](uint8_t r, uint8_t g, uint8_t b) {
    for (int i = 0; i < W * H; i++) { img[i * 3] = r; img[i * 3 + 1] = g; img[i * 3 + 2] = b; }
    c.fill(C_WHITE);
    dither::epdoptimize(c, 0, 0, W, H, img.data());
  };
  // expectations as the reference library (epdoptimize 1.4.2 in Node) gives them, pixel for pixel
  solid(255, 255, 255);  // white: about 1 % yellow dots, nothing else
  int white = count(W, H, C_WHITE), other = W * H - white - count(W, H, C_YELLOW);
  CHECK(white >= W * H * 98 / 100 && other == 0, "white: %d white, %d other", white, other);
  solid(0, 0, 0);
  CHECK(count(W, H, C_BLACK) == W * H, "black stays black: %d", count(W, H, C_BLACK));
  solid(0, 255, 255);  // cyan: outside the hull, mixed from blue and white only (no warm speckles)
  CHECK(count(W, H, C_BLUE) + count(W, H, C_WHITE) == W * H && count(W, H, C_BLUE) > W * H / 3,
        "cyan = blue + white: blue %d white %d", count(W, H, C_BLUE), count(W, H, C_WHITE));
  solid(128, 128, 128);  // mid grey in sRGB code values: red, green, blue and white, no black
  CHECK(count(W, H, C_BLACK) == 0 && count(W, H, C_WHITE) > W * H / 5 && count(W, H, C_RED) > W * H / 5 &&
            count(W, H, C_GREEN) > W * H / 5 && count(W, H, C_BLUE) > W * H / 10,
        "grey mix: k %d w %d r %d g %d b %d", count(W, H, C_BLACK), count(W, H, C_WHITE), count(W, H, C_RED),
        count(W, H, C_GREEN), count(W, H, C_BLUE));
  // edges: 1x1 and one column, nothing written outside
  c.fill(C_RED);
  uint8_t one[3] = {255, 255, 255};
  dither::epdoptimize(c, 5, 5, 1, 1, one);
  CHECK(px[5 * Canvas::W + 5] == C_WHITE && px[5 * Canvas::W + 6] == C_RED && px[6 * Canvas::W + 5] == C_RED, "1x1");
  dither::epdoptimize(c, 0, 0, 1, H, img.data());
  CHECK(px[1] == C_RED, "column stays in its column");
  // both methods via photo() (crop + resample), same picture
  std::vector<uint8_t> grad(200 * 100 * 3);
  for (int j = 0; j < 100; j++)
    for (int i = 0; i < 200; i++) {
      uint8_t* q = &grad[(j * 200 + i) * 3];
      q[0] = (uint8_t)(i * 255 / 199); q[1] = (uint8_t)(j * 255 / 99); q[2] = 128;
    }
  for (int m = 0; m < 2; m++) {
    dither::method = m ? dither::EPDOPTIMIZE : dither::LINEAR_SIERRA;
    c.fill(9);
    dither::photo(c, 10, 10, 120, 80, grad.data(), 200, 100);
    int set = 0, outside = 0;
    for (int j = 0; j < Canvas::H; j++)
      for (int i = 0; i < Canvas::W; i++) {
        bool in = i >= 10 && i < 130 && j >= 10 && j < 90;
        if (in) set += px[j * Canvas::W + i] < 6;
        else outside += px[j * Canvas::W + i] != 9;
      }
    CHECK(set == 120 * 80 && outside == 0, "photo method %d: %d set, %d outside", m, set, outside);
  }
  dither::method = dither::LINEAR_SIERRA;
}

// NASA picture of the day: the first item of the feed, HTML and entities out, picture URL, due time
static void testApod() {
  const std::string feed =
      "<rss><channel><title>APOD Basic</title><item>\n\t\t<title>Deep &amp; Dark</title>\n"
      "\t\t<pubDate>Mon, 07 Dec 2026 05:05:00 +0000</pubDate>\n"
      "\t\t<apod:hdurl>https://assets.example/apod/2026/december/M31.JPG?w=1824&#038;h=1227&#038;fit=clip</apod:hdurl>\n"
      "\t\t<apod:credit>\n<![CDATA[<a href=\"x\">Kay Ogetay</a> &amp; <b>Team</b>]]>\n</apod:credit>\n"
      "\t\t<apod:explanation>\n<![CDATA[<strong>Explanation:</strong> Dark dust <a href=\"y\">lane</a>s cross "
      "<a href=\"z\">M31</a>.<br>Light &#8211; old.<p>Next</p>]]>\n</apod:explanation>\n"
      "</item><item><title>Older</title></item></channel></rss>";
  Apod a;
  CHECK(apod::parse(feed.data(), feed.size(), a), "parse");
  CHECK(a.title == "Deep & Dark", "title '%s'", a.title.c_str());
  CHECK(a.published == tu::utcMake(2026, 12, 7, 5, 5, 0), "date %lld", (long long)a.published);
  CHECK(a.credit == "Kay Ogetay & Team", "credit '%s'", a.credit.c_str());
  CHECK(a.explanation == "Dark dust lanes cross M31. Light - old. Next", "explanation '%s'", a.explanation.c_str());
  CHECK(a.image == "https://assets.example/apod/2026/december/M31.JPG", "image '%s'", a.image.c_str());
  CHECK(apod::imageUrl(a, 544, 420) == a.image + "?w=544&h=420&fit=clip", "url %s", apod::imageUrl(a, 544, 420).c_str());
  CHECK(!apod::due(a, a.published + 23 * 3600) && apod::due(a, a.published + 24 * 3600), "due after a day");
  // cut after the first item (the device hangs up there), a video day, nothing usable
  std::string cut = feed.substr(0, feed.find("</item>") + 7);
  Apod b;
  CHECK(apod::parse(cut.data(), cut.size(), b) && b.title == a.title, "first item only");
  std::string video = "<item><title>Solar Wind</title><apod:hdurl>https://www.youtube.com/embed/abc</apod:hdurl></item>";
  CHECK(apod::parse(video.data(), video.size(), b) && b.image.empty() && apod::imageUrl(b, 10, 10).empty(), "video day");
  // the feed links the unscaled original: the device must ask the scaling image server instead
  std::string dam = "<item><title>Furnace</title><apod:hdurl>https://assets.science.nasa.gov/content/dam/science/cds/"
                    "apod/apod/2026/december/2000x1321NGRST_Fornax.jpg</apod:hdurl></item>";
  CHECK(apod::parse(dam.data(), dam.size(), b) &&
            apod::imageUrl(b, 544, 420) == "https://assets.science.nasa.gov/dynamicimage/assets/science/cds/apod/apod/"
                                           "2026/december/2000x1321NGRST_Fornax.jpg?w=544&h=420&fit=clip",
        "original -> image server: %s", apod::imageUrl(b, 544, 420).c_str());
  std::string half = "<item><title>Half";
  CHECK(!apod::parse(half.data(), half.size(), b), "broken item");
  CHECK(!apod::parse("", 0, b) && apod::due(b, 0), "empty");
}

static void testPicture() {
  Photo p;
  CHECK(!image::decode(nullptr, 0, p) && !p.rgb, "empty picture");
  const uint8_t html[] = "<html>no picture</html>";
  CHECK(!image::decode(html, sizeof html, p) && !p.rgb, "HTTP 200 with HTML");
  std::ifstream file("host/demo/photo.jpg", std::ios::binary);
  std::vector<uint8_t> jpeg(std::istreambuf_iterator<char>(file), {});
  CHECK(jpeg.size() > 2, "missing demo picture");
  if (jpeg.size() <= 2) return;
  CHECK(!image::decode(jpeg.data(), jpeg.size() - 2, p) && !p.rgb, "truncated JPEG");
  CHECK(image::decode(jpeg.data(), jpeg.size(), p) && p.w == 480 && p.h == 270, "valid JPEG after failure");
  image::release(p);
}

static void testLayout(const char* dir) {
  time_t now = tu::localMake(2026, 11, 27, 12, 10, 0);
  std::vector<uint8_t> rgb(480 * 270 * 3);
  for (size_t i = 0; i < rgb.size(); i++) rgb[i] = (uint8_t)(i * 37);
  Model m = base(now);
  render("normal", m, dir);
  m.photo = {rgb.data(), 480, 270};
  render("photo", m, dir);
  uint8_t px1[3] = {200, 10, 10};
  m.photo = {px1, 1, 1};
  render("photo_1x1", m, dir);
  m.photo = {};

  // NASA's picture of the day instead of the story: wide, tall and no picture, long texts, not reachable
  Model ap = base(now);
  ap.apodMode = ap.apodOk = true;
  ap.apod.title = "Deep Andromeda";
  ap.apod.credit = "Kay Ogetay";
  ap.apod.published = tu::utcMake(2026, 12, 7, 5, 5, 0);
  ap.apod.explanation = "What are those clouds surrounding the Andromeda galaxy? This galaxy is often imaged because "
                        "it is the nearest large spiral galaxy. The picture is so deep that unfamiliar filaments appear.";
  ap.photo = {rgb.data(), 480, 270};
  render("apod_wide", ap, dir);
  ap.photo = {rgb.data(), 270, 480};
  render("apod_tall", ap, dir);
  ap.photo = {};
  render("apod_no_picture", ap, dir);
  ap.photo = {rgb.data(), 480, 270};
  ap.apod.title = "The Northern Lights Over a Frozen Lake Under a Sky Full of Stars and a Rising Moon at Dawn";
  ap.apod.credit = "A Very Long List of Photographers, Observatories and Image Processing Teams";
  render("apod_long", ap, dir);
  ap.apodOk = false;
  render("apod_unreachable", ap, dir);

  Model x = base(now); x.weather.ok = false; render("no_weather", x, dir);
  x = base(now); x.newsOk = false; render("no_news", x, dir);
  x = base(now); x.calOk = false; render("no_calendar", x, dir);
  x = base(now); x.events.clear(); render("no_events", x, dir);
  x = base(now); x.weather.days.clear(); render("no_days", x, dir);
  x = base(now); x.weather.days.resize(2); render("two_days", x, dir);
  x = base(now); x.weather.hours.resize(3); render("three_hours", x, dir);
  x = base(now); x.weather.hours.clear(); render("no_hours", x, dir);
  x = base(now); for (auto& d : x.weather.days) d.sunrise = d.sunset = 0; render("no_sun_times", x, dir);
  x = base(now);
  x.weather.temp = x.weather.feels = x.weather.wind = NAN;
  for (auto& d : x.weather.days) d.tmax = d.tmin = d.pop = NAN;
  for (auto& h : x.weather.hours) h.temp = h.pop = h.precip = NAN;
  render("all_nan", x, dir);
  x = base(now);
  x.weather.temp = -23.6f; x.weather.feels = -31; x.weather.wind = 123; x.weather.code = 99;
  for (auto& d : x.weather.days) { d.tmax = -18; d.tmin = -27; d.pop = 100; }
  render("deep_frost", x, dir);
  x = base(now); x.weather.temp = 38.4f; x.weather.feels = 41;
  for (auto& d : x.weather.days) { d.tmax = 36; d.tmin = 24; }
  render("heat", x, dir);
  x = base(now); for (auto& h : x.weather.hours) h.temp = 5; render("flat_curve", x, dir);
  x = base(now); x.status = "Daten alt"; x.batteryPct = 3; render("status_low_battery", x, dir);
  x = base(now); x.batteryPct = -1; x.usbPower = true; render("usb_no_battery", x, dir);
  x = base(now); x.indoorTemp = NAN; x.indoorHum = NAN; render("no_sensor", x, dir);
  x = base(now); x.fuelPrice = NAN; x.fuelAvg = NAN; render("no_fuel", x, dir);
  x = base(now); x.fuelPrice = NAN; render("only_avg", x, dir);
  x = base(now); x.fuelAvg = 1.70f; render("fuel_dearer", x, dir);
  x = base(now); x.fuelAvg = 1.77f; x.status = "offline"; render("fuel_marginal_offline", x, dir);
  x = base(now); x.fuelPrice = 12.345f; x.fuelAvg = 11.9f; x.status = "Daten alt"; render("fuel_long_numbers", x, dir);
  x = base(now);
  x.events.clear();
  for (int i = 0; i < 30; i++) {
    CalEvent e;
    e.title = i % 3 ? "Ein sehr sehr langer Termintitel der nie und nimmer in eine Zeile passt " + std::to_string(i) : "Kurz";
    e.location = "Unterwegs an einem sehr langen Ort mit Strasse und Hausnummer";
    e.start = now + (i / 3) * 86400 + i * 600; e.end = e.start + 3600; e.allDay = i % 7 == 0;
    if (e.allDay) e.end = e.start + 3 * 86400;
    x.events.push_back(e);
  }
  render("many_long_events", x, dir);
  x = base(now); x.news.kicker = ""; x.news.lead = ""; render("news_title_only", x, dir);
  x = base(now);
  x.news.title = "Diese absichtlich ueberlange Schlagzeile soll pruefen was passiert wenn der Titel nicht mehr in vier Zeilen passt und immer weitergeht";
  x.news.lead = std::string(800, 'x');
  x.photo = {rgb.data(), 480, 270};
  render("news_overlong", x, dir);
  x = base(now); x.news.title = std::string(300, 'W'); x.news.kicker = std::string(200, 'K'); render("news_one_long_word", x, dir);
  // times of day for the chart's sun labels
  int times[][2] = {{0, 0}, {6, 0}, {7, 40}, {15, 50}, {16, 35}, {16, 55}, {22, 30}};
  for (auto& t : times) {
    Model y = base(tu::localMake(2026, 11, 27, t[0], t[1], 0));
    char n[32];
    snprintf(n, sizeof n, "at_%02d%02d", t[0], t[1]);
    render(n, y, dir);
  }
  // ventilation coach: big (moisture, urgent, cooling), small hint, empty history
  auto coach = [&](const char* name, float ti, float rhi, float to, float rho, bool big, bool history) {
    Model y = base(now);
    y.indoorTemp = ti; y.indoorHum = rhi; y.weather.temp = to; y.weather.humidity = rho;
    for (auto& h : y.weather.hours) h.temp += to - 2.3f;
    y.air = air::advise(ti, rhi, to, rho, y.weather.wind, 0, 0.60f, AirAdvice::NONE);
    y.airOverlay = big;
    if (history)
      for (int k = 24; k >= 1; k--) y.rhHistory.push_back({now - k * 1800, rhi - k * 0.4f});
    CHECK(y.air.kind != AirAdvice::NONE, "%s: advice expected", name);
    render(name, y, dir);
  };
  coach("air_urgent", 21.5f, 60, 2, 85, true, true);
  coach("air_dry", 21, 63, 11, 72, true, true);
  coach("air_cool", 27.5f, 50, 24, 55, true, false);
  coach("air_hint", 21, 63, 11, 72, false, false);
  coach("air_no_history", 21, 70, -12, 80, true, false);  // also: corner below the dew point
  {  // heat without an hourly forecast: no graph, still the bars
    Model y = base(now);
    y.indoorTemp = 28; y.indoorHum = 45; y.weather.temp = 22; y.weather.humidity = 50;
    y.weather.hours.clear();
    y.air = air::advise(28, 45, 22, 50, 3, 0, 0.60f, AirAdvice::NONE);
    y.airOverlay = true;
    render("air_cool_no_hours", y, dir);
  }
  // who is home: all, nobody, unknown, not set up
  auto greens = [&](const Model& y) {  // green pixels in the status line
    render("home", y, dir);
    int n = 0;
    for (int i = 453 * Canvas::W; i < Canvas::W * Canvas::H; i++) n += g_px[i] == C_GREEN;
    return n;
  };
  x = base(now); for (auto& p : x.people) p.state = 'h'; const int all = greens(x);
  for (auto& p : x.people) p.state = 'a'; CHECK(greens(x) == 0, "nobody home: no green tile");
  for (auto& p : x.people) p.state = '?'; CHECK(greens(x) == 0, "unknown: no green tile");
  x.people[0].state = 'h'; const int one = greens(x);
  CHECK(one > 1000 && all > 3 * one, "green tiles: one %d, all %d", one, all);
  for (auto& p : x.people) p.state = 'h';
  x.party = true;
  render("party", x, dir);
  const std::vector<uint8_t> party = g_px;
  auto at = [&](int px, int py) { return g_px[py * 800 + px]; };
  for (int px : {100, 300, 500, 700}) CHECK(at(px, 305) == C_YELLOW, "a golden crown for everyone (%d)", px);
  CHECK(at(700, 317) + at(701, 317) == C_RED + C_BLUE && at(700, 317) != at(701, 317), "the last jewels are purple");
  x.status = "Daten alt"; x.batteryPct = 4; render("party", x, dir);
  CHECK(party == g_px, "party: the whole panel, no status line");
  x.guest = {"Emil", 'm', 'a'}; render("party", x, dir);
  CHECK(party == g_px, "guest away: the usual party");
  x.guest.state = 'h'; render("party_bonus", x, dir);
  CHECK(party != g_px, "guest is here: bonus level");
  x.people.resize(1); x.people[0].name = std::string(60, 'W'); render("party_one", x, dir);
  x.guest.name = std::string(60, 'W'); render("party_one_bonus", x, dir);
  x.people.assign(14, {"Miriam", 'w', 'h'}); render("party_many", x, dir);
  x.people.clear(); CHECK(greens(x) == 0, "not set up: nothing drawn");
  {  // a full status line: data old, battery low and the coach hint - the people still fit
    Model y = base(now);
    y.status = "Daten alt"; y.batteryPct = 4;
    y.indoorTemp = 21; y.indoorHum = 63; y.weather.humidity = 72; y.weather.temp = 11;
    y.air = air::advise(21, 63, 11, 72, 3, 0, 0.60f, AirAdvice::NONE);
    CHECK(greens(y) > 1000, "crowded status line: who is home is missing");
  }
  // notices
  Canvas c(g_px.data());
  layout::renderNotice(c, "Akku leer", "Bitte aufladen.");
  layout::renderNotice(c, "", "");
  layout::renderMessage(c, "Keine WLAN-Verbindung", std::string(2000, 'a').c_str());
}

// A panel that pulls BUSY low in the given spans (ms since the start of the refresh), looked at after `from` ms.
static void testPanel() {
  typedef std::vector<std::pair<uint32_t, uint32_t>> Spans;
  uint32_t t0, t;
  int naps;
  auto wait = [&](const Spans& busy, uint32_t from = 0, bool canSleep = true, uint32_t start = 1000) {
    t0 = start; t = start + from; naps = 0;
    auto low = [&](uint32_t at) { for (auto& s : busy) if (at - t0 >= s.first && at - t0 < s.second) return true; return false; };
    return panel::waitRefresh(t0, [&] { return t; }, [&] { return low(t); }, [&] {
      naps++;
      if (!canSleep) { t++; return; }
      for (int i = 0; i < 1000 && low(t); i++) t++;  // wakes when BUSY rises, at the latest after 1 s
    }, [&] { t += 5; });
  };
  auto about = [](uint32_t a, uint32_t b) { return a >= b && a <= b + 10; };
  const Spans usual = {{2, 29200}};
  CHECK(about(wait(usual), 29200) && t - t0 < 29300 && naps == 30, "refresh of 29.2 s: %u naps", naps);
  CHECK(about(wait(usual, 20001), 29200) && naps == 10, "the driver gave up after 20 s: the rest is waited for");
  CHECK(about(wait(usual, 0, false), 29200), "sleep refused: the same by polling");
  CHECK(about(wait(usual, 0, true, 0xFFFFFFFFu - 9000), 29200), "millis() wraps during the refresh");
  CHECK(about(wait({{900, 25000}}), 25000), "BUSY starts late");
  for (uint32_t at : {1600u, 12000u, 12999u, 28000u})
    CHECK(about(wait({{2, at}, {at + 40, 29200}}), 29200), "BUSY high for 40 ms at %u is not the end", at);
  CHECK(wait({}) == 0 && t - t0 < 1600, "no panel: noticed after 1.5 s");
  CHECK(wait({{2, 300}}) == 0 && t - t0 < 1600, "only a pulse: no refresh");
  CHECK(wait({{2, 3900}}) == 0, "too short for a refresh");
  CHECK(wait({{2, 900000}}) == 0 && t - t0 < 61001, "stuck: given up after %u ms", t - t0);
  CHECK(wait(usual, 40000) == 40000, "looked at after it was done");
}

int main(int argc, char** argv) {
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  testText();
  testTime();
  testNews();
  testFuel();
  testHome();
  testPanel();
  testAir();
  testDither();
  testPicture();
  testApod();
  testLayout(argc > 1 ? argv[1] : ".");
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
