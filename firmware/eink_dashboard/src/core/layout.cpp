#include "layout.h"
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <functional>
#include <string>
#include "dither.h"
#include "fuel.h"
#include "text.h"
#include "timeutil.h"
#include "weather.h"

namespace layout {
namespace {

// ---------------------------------------------------------------- geometry
// Two columns above a full-width footer, weather across the top of both:
//   left  (LEFT_X .. LEFT_X1): today - weather now, the next 24 h, then the calendar
//   right (RIGHT_X .. 800-M) : the next 4 days, then one SRF story
const int M = 8;                        // outer margin left / top / right (bottom: footer)
const int TOP = M;                      // top of the weather band
const int FOOT_Y = 456;                 // footer line
const int LEFT_X = M, LEFT_X1 = 490;    // left column
const int RIGHT_X = 514, RIGHT_W = 800 - M - RIGHT_X;
const int RULE_X = (LEFT_X1 + RIGHT_X) / 2;  // column rule, centred in the gutter
const int STATS_X = 334;                // max / min / rain / wind list, right part of "now"
const int CHART_Y0 = TOP + 110, CHART_Y1 = TOP + 146;  // 24-h chart (hour labels below)
const int WX_H = CHART_Y1 + 23;         // rule under the weather on the left (air below the hour labels)
const int CAL_Y = WX_H + 9;             // calendar start
const int FC_H = CHART_Y0 - 2;          // rule under the forecast on the right, level with the chart
const int NEWS_Y = FC_H + 12;           // SRF story start
const int PHOTO_H = RIGHT_W * 9 / 16;   // SRF teaser images are 16:9 ...
const int PHOTO_MIN = 120;              // ... cropped flatter (down to this) if the text needs room

// fonts
#define F_TINY u8g2_font_helvR08_tf
#define F_TINY_B u8g2_font_helvB08_tf
#define F_SMALL u8g2_font_helvR10_tf
#define F_SMALL_B u8g2_font_helvB10_tf
#define F_BODY u8g2_font_fur11_tf
#define F_BODY_B u8g2_font_fub11_tf
#define F_TEXT u8g2_font_fur14_tf
#define F_TEXT_B u8g2_font_fub14_tf
#define F_HEAD u8g2_font_fub17_tf
#define F_BIG u8g2_font_logisoso58_tf
#define F_BIG_S u8g2_font_logisoso46_tf

std::string fmt(const char* f, double v) {
  char b[32];
  snprintf(b, sizeof b, f, v);
  return b;
}
std::string deg(float v) {  // "7°" with proper minus and no "-0"
  if (isnan(v)) return "-";
  int r = (int)lroundf(v);
  char b[16];
  snprintf(b, sizeof b, "%d\xC2\xB0", r == 0 ? 0 : r);
  return b;
}

// ---------------------------------------------------------------- SDF painter
// Shapes are described by a signed distance function; painting "grown" versions
// in black first gives every icon a clean outline.
using Sdf = std::function<float(float, float)>;

void paint(Canvas& c, float x0, float y0, float x1, float y1, const Sdf& f, float grow, uint8_t col,
           uint8_t col2 = C_NONE, int level = 16) {
  static const uint8_t B4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  for (int y = (int)floorf(y0 - grow - 1); y <= (int)ceilf(y1 + grow + 1); y++)
    for (int x = (int)floorf(x0 - grow - 1); x <= (int)ceilf(x1 + grow + 1); x++)
      if (f(x + 0.5f, y + 0.5f) <= grow) {
        bool on = level >= 16 || B4[(y & 3) * 4 + (x & 3)] < level;
        c.pixel(x, y, on ? col : col2);
      }
}

float sdCircle(float x, float y, float cx, float cy, float r) { return hypotf(x - cx, y - cy) - r; }
float sdCapsule(float x, float y, float ax, float ay, float bx, float by, float r) {
  float px = x - ax, py = y - ay, vx = bx - ax, vy = by - ay;
  float t = (px * vx + py * vy) / (vx * vx + vy * vy);
  t = t < 0 ? 0 : (t > 1 ? 1 : t);
  return hypotf(px - t * vx, py - t * vy) - r;
}
float sdRoundBox(float x, float y, float cx, float cy, float hw, float hh, float r) {
  float qx = fabsf(x - cx) - hw + r, qy = fabsf(y - cy) - hh + r;
  return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - r;
}

// ---------------------------------------------------------------- weather icons
enum Kind { K_CLEAR, K_MOSTLY, K_PARTLY, K_CLOUDY, K_FOG, K_DRIZZLE, K_RAIN, K_SNOW, K_SLEET, K_SHOWER, K_SNOWSHOWER, K_THUNDER };

Kind kindFor(int code) {
  switch (code) {
    case 0: return K_CLEAR;
    case 1: return K_MOSTLY;
    case 2: return K_PARTLY;
    case 3: return K_CLOUDY;
    case 45: case 48: return K_FOG;
    case 51: case 53: case 55: return K_DRIZZLE;
    case 56: case 57: case 66: case 67: return K_SLEET;
    case 61: case 63: case 65: return K_RAIN;
    case 71: case 73: case 75: case 77: return K_SNOW;
    case 80: case 81: case 82: return K_SHOWER;
    case 85: case 86: return K_SNOWSHOWER;
    case 95: case 96: case 99: return K_THUNDER;
    default: return K_CLOUDY;
  }
}

void sun(Canvas& c, float cx, float cy, float r, float o) {
  for (int pass = 0; pass < 2; pass++) {
    float g = pass == 0 ? o : 0;
    uint8_t col = pass == 0 ? C_BLACK : C_YELLOW;
    for (int i = 0; i < 8; i++) {
      float a = i * (float)M_PI / 4, ca = cosf(a), sa = sinf(a);
      float r0 = r * 1.38f, r1 = r * 1.78f, w = r * 0.13f;
      paint(c, cx - r1, cy - r1, cx + r1, cy + r1, [=](float x, float y) {
        return sdCapsule(x, y, cx + ca * r0, cy + sa * r0, cx + ca * r1, cy + sa * r1, w);
      }, g, col);
    }
    paint(c, cx - r, cy - r, cx + r, cy + r, [=](float x, float y) { return sdCircle(x, y, cx, cy, r); }, g, col);
  }
}

void moon(Canvas& c, float cx, float cy, float r, float o) {
  auto f = [=](float x, float y) {
    return fmaxf(sdCircle(x, y, cx, cy, r), -sdCircle(x, y, cx + r * 0.55f, cy - r * 0.35f, r * 0.85f));
  };
  paint(c, cx - r, cy - r, cx + r, cy + r, f, o, C_BLACK);
  paint(c, cx - r, cy - r, cx + r, cy + r, f, 0, C_YELLOW);
}

// cloud of width w centred at (cx, cy); fill can be a tint (level/16 of `fill2`)
void cloud(Canvas& c, float cx, float cy, float w, float o, uint8_t fill = C_WHITE, uint8_t fill2 = C_NONE,
           int level = 16) {
  auto f = [=](float x, float y) {
    float d = sdRoundBox(x, y, cx, cy + 0.14f * w, 0.46f * w, 0.14f * w, 0.14f * w);
    d = fminf(d, sdCircle(x, y, cx - 0.2f * w, cy + 0.04f * w, 0.2f * w));
    d = fminf(d, sdCircle(x, y, cx + 0.05f * w, cy - 0.06f * w, 0.27f * w));
    d = fminf(d, sdCircle(x, y, cx + 0.27f * w, cy + 0.08f * w, 0.17f * w));
    return d;
  };
  float x0 = cx - 0.5f * w, x1 = cx + 0.5f * w, y0 = cy - 0.35f * w, y1 = cy + 0.3f * w;
  paint(c, x0, y0, x1, y1, f, o, C_BLACK);
  if (level >= 16) paint(c, x0, y0, x1, y1, f, 0, fill);
  else {
    paint(c, x0, y0, x1, y1, f, 0, C_WHITE);
    paint(c, x0, y0, x1, y1, f, 0, fill2, C_NONE, level);
  }
}

void drops(Canvas& c, float cx, float top, float w, int n, float len, uint8_t col) {
  float step = w / n;
  for (int i = 0; i < n; i++) {
    float x = cx - w / 2 + step * (i + 0.5f) + 2;
    float y = top + (i % 2) * len * 0.35f;
    float t = fmaxf(1.6f, w * 0.05f);
    c.thickLine(x, y, x - len * 0.35f, y + len, t, col);
  }
}

void flakes(Canvas& c, float cx, float top, float w, int n, float s) {
  float step = w / n;
  for (int i = 0; i < n; i++) {
    float x = cx - w / 2 + step * (i + 0.5f), y = top + s + (i % 2) * s * 0.9f;
    for (int k = 0; k < 3; k++) {
      float a = k * (float)M_PI / 3;
      c.thickLine(x - cosf(a) * s, y - sinf(a) * s, x + cosf(a) * s, y + sinf(a) * s, fmaxf(1.2f, s * 0.3f), C_BLUE);
    }
  }
}

void bolt(Canvas& c, float cx, float top, float s, float o) {
  float p[] = {cx + 0.1f * s, top, cx - 0.3f * s, top + 0.55f * s, cx - 0.02f * s, top + 0.55f * s,
               cx - 0.15f * s, top + s, cx + 0.32f * s, top + 0.38f * s, cx + 0.04f * s, top + 0.38f * s};
  for (int i = 0; i < 6; i++)
    c.thickLine(p[2 * i], p[2 * i + 1], p[2 * ((i + 1) % 6)], p[2 * ((i + 1) % 6) + 1], o * 2 + 1, C_BLACK);
  c.fillPolygon(p, 6, C_YELLOW);
}

// Icon in a square box of size s centred at (cx, cy).
void icon(Canvas& c, int code, bool day, float cx, float cy, float s) {
  float o = fmaxf(1.0f, s / 42.0f);
  Kind k = kindFor(code);
  auto smallSun = [&](float dx, float dy, float r) {
    if (day) sun(c, cx + dx, cy + dy, r, o);
    else moon(c, cx + dx, cy + dy, r * 1.25f, o);
  };
  switch (k) {
    case K_CLEAR:
      if (day) sun(c, cx, cy, s * 0.26f, o);
      else moon(c, cx, cy, s * 0.36f, o);
      break;
    case K_MOSTLY:
      smallSun(-s * 0.06f, -s * 0.06f, s * 0.24f);
      cloud(c, cx + s * 0.2f, cy + s * 0.22f, s * 0.5f, o);
      break;
    case K_PARTLY:
      smallSun(-s * 0.16f, -s * 0.14f, s * 0.2f);
      cloud(c, cx + s * 0.06f, cy + s * 0.12f, s * 0.8f, o);
      break;
    case K_CLOUDY:
      cloud(c, cx - s * 0.16f, cy - s * 0.12f, s * 0.62f, o, C_WHITE, C_BLACK, 6);
      cloud(c, cx + s * 0.06f, cy + s * 0.1f, s * 0.84f, o);
      break;
    case K_FOG:
      cloud(c, cx, cy - s * 0.12f, s * 0.8f, o);
      for (int i = 0; i < 3; i++) {
        float y = cy + s * (0.2f + 0.12f * i), a = cx - s * 0.4f + (i % 2) * s * 0.08f;
        c.thickLine(a, y, a + s * 0.72f, y, fmaxf(2, s * 0.06f), C_BLACK);
      }
      break;
    case K_DRIZZLE:
    case K_RAIN:
    case K_SLEET:
    case K_SNOW:
    case K_THUNDER: {
      bool dark = k != K_DRIZZLE;
      cloud(c, cx, cy - s * 0.14f, s * 0.86f, o, C_WHITE, C_BLACK, dark ? 5 : 16);
      float top = cy + s * 0.2f;
      if (k == K_DRIZZLE) drops(c, cx, top, s * 0.6f, 3, s * 0.14f, C_BLUE);
      if (k == K_RAIN) drops(c, cx, top, s * 0.7f, code == 65 ? 5 : 4, s * 0.24f, C_BLUE);
      if (k == K_SNOW) flakes(c, cx, top, s * 0.7f, 3, s * 0.075f);
      if (k == K_SLEET) { drops(c, cx - s * 0.12f, top, s * 0.4f, 2, s * 0.2f, C_BLUE); flakes(c, cx + s * 0.22f, top, s * 0.25f, 1, s * 0.07f); }
      if (k == K_THUNDER) bolt(c, cx + s * 0.02f, cy + s * 0.08f, s * 0.42f, o);
      break;
    }
    case K_SHOWER:
    case K_SNOWSHOWER:
      smallSun(-s * 0.18f, -s * 0.2f, s * 0.18f);
      cloud(c, cx + s * 0.06f, cy - s * 0.02f, s * 0.78f, o);
      if (k == K_SHOWER) drops(c, cx + s * 0.06f, cy + s * 0.3f, s * 0.5f, 3, s * 0.2f, C_BLUE);
      else flakes(c, cx + s * 0.06f, cy + s * 0.3f, s * 0.5f, 3, s * 0.07f);
      break;
  }
}

// small UI glyphs ------------------------------------------------------------
void arrowUp(Canvas& c, int x, int y, int s, uint8_t col) {  // y = baseline
  float p[] = {(float)x, (float)y, (float)x + s, (float)y, x + s / 2.0f, (float)y - s};
  c.fillPolygon(p, 3, col);
}
void arrowDown(Canvas& c, int x, int y, int s, uint8_t col) {
  float p[] = {(float)x, (float)y - s, (float)x + s, (float)y - s, x + s / 2.0f, (float)y};
  c.fillPolygon(p, 3, col);
}
void dropGlyph(Canvas& c, float x, float y, float s, uint8_t col) {  // y = baseline
  float cx = x + s * 0.5f, cy = y - s * 0.38f, r = s * 0.36f;
  paint(c, x, y - s, x + s, y, [=](float px, float py) {
    float d = sdCircle(px, py, cx, cy, r);
    float tip = sdCapsule(px, py, cx, y - s * 1.02f, cx, cy, 0.5f);
    // cone between tip and circle
    float t = (py - (y - s)) / (cy - (y - s));
    if (t >= 0 && t <= 1) d = fminf(d, fabsf(px - cx) - r * t * 0.92f);
    return fminf(d, tip);
  }, 0, col);
}
void windGlyph(Canvas& c, float x, float y, float s, uint8_t col) {
  float t = fmaxf(1.4f, s * 0.12f);
  c.thickLine(x, y - s * 0.75f, x + s * 0.7f, y - s * 0.75f, t, col);
  c.thickLine(x, y - s * 0.45f, x + s * 0.95f, y - s * 0.45f, t, col);
  c.thickLine(x, y - s * 0.15f, x + s * 0.55f, y - s * 0.15f, t, col);
}
void battery(Canvas& c, int x, int y, int pct, bool usb) {  // y = baseline, 22x11
  c.rect(x, y - 10, 20, 11, C_BLACK);
  c.fillRect(x + 20, y - 7, 2, 5, C_BLACK);
  if (pct >= 0) {
    int w = (int)lroundf(16 * pct / 100.0f);
    c.fillRect(x + 2, y - 8, w, 7, pct <= 15 ? C_RED : (pct <= 35 ? C_YELLOW : C_GREEN));
  }
  if (usb) {
    float p[] = {x + 11.f, y - 12.f, x + 6.f, y - 4.f, x + 10.f, y - 4.f, x + 9.f, y + 2.f, x + 15.f, y - 6.f, x + 11.f, y - 6.f};
    c.fillPolygon(p, 6, C_BLACK);
  }
}

// ---------------------------------------------------------------- sections
// current conditions: icon, temperature, feels-like, description; to the right a list of
// today's max / min / rain chance and the wind, label left, value right-aligned
void drawNow(Canvas& c, const Model& m, int x0, int x1) {
  const Weather& w = m.weather;
  icon(c, w.code, w.isDay, x0 + 38, TOP + 42, 76);
  int tx = x0 + 84, tEnd = STATS_X - 14;
  // temperature with the feels-like value beside it; a size smaller for "-13°" so both fit
  std::string t = deg(w.temp), feels = deg(w.feels);
  int fw = std::max(text::width(F_SMALL, "gefühlt"), text::width(F_TEXT_B, feels));
  const uint8_t* tf = tx + text::width(F_BIG, t) + 6 + fw <= tEnd ? F_BIG : F_BIG_S;
  int tw = text::draw(c, tf, tx, TOP + 68, t, C_BLACK);
  text::draw(c, F_SMALL, tx + tw + 6, TOP + 28, "gefühlt", C_BLACK);
  text::draw(c, F_TEXT_B, tx + tw + 6, TOP + 50, feels, C_BLACK);
  // description under the temperature; if too long there, it starts under the icon instead
  std::string desc = weather::describe(w.code, w.isDay);
  int dx = text::width(F_TEXT_B, desc) <= tEnd - tx ? tx : x0 + 4;
  const uint8_t* df = text::width(F_TEXT_B, desc) <= tEnd - dx ? F_TEXT_B : F_BODY_B;
  text::draw(c, df, dx, TOP + 94, text::ellipsize(df, desc, tEnd - dx), C_BLACK);

  // today: label left, value right-aligned
  const WeatherDay* d = w.days.empty() ? nullptr : &w.days[0];
  struct Row { const char* label; std::string value; };
  Row rows[] = {{"Max", d ? deg(d->tmax) : "-"},
                {"Min", d ? deg(d->tmin) : "-"},
                {"Regen", d && !isnan(d->pop) ? fmt("%.0f%%", d->pop) : "-"},
                {"Wind", isnan(w.wind) ? "-" : fmt("%.0f km/h", w.wind)}};
  for (int i = 0; i < 4; i++) {
    int y = TOP + 22 + 22 * i, gx = STATS_X;
    if (i == 0) arrowUp(c, gx + 1, y - 1, 10, C_RED);
    if (i == 1) arrowDown(c, gx + 1, y - 1, 10, C_BLUE);
    if (i == 2) dropGlyph(c, gx, y + 1, 13, C_BLUE);
    if (i == 3) windGlyph(c, gx, y, 13, C_BLACK);
    text::draw(c, F_BODY, gx + 20, y, rows[i].label, C_BLACK);
    text::drawRight(c, F_BODY_B, x1, y, rows[i].value, C_BLACK);
  }
}

// next 4 days as columns: weekday, icon, max / min, rain chance (every row in every column)
void drawForecast(Canvas& c, const Model& m, int x0, int x1) {
  const Weather& w = m.weather;
  int n = 4, colW = (x1 - x0) / n;
  if (n > (int)w.days.size() - 1) n = (int)w.days.size() - 1;
  // max/min side by side. In deep frost ("-12° -15°") the whole row gets smaller type,
  // then drops the degree signs, so the columns never touch and the row stays uniform.
  struct Lvl { const uint8_t *hi, *lo; bool degSign; };
  static const Lvl LVL[] = {{F_BODY_B, F_BODY, true}, {F_SMALL_B, F_SMALL, true}, {F_SMALL_B, F_SMALL, false}};
  auto label = [](float v, bool degSign) { return degSign ? deg(v) : isnan(v) ? "-" : fmt("%.0f", (double)lroundf(v)); };
  int lv = 0;
  for (int i = 0; i < n; i++) {
    const WeatherDay& d = w.days[i + 1];
    while (lv < 2 && text::width(LVL[lv].hi, label(d.tmax, LVL[lv].degSign)) + 6 +
                         text::width(LVL[lv].lo, label(d.tmin, LVL[lv].degSign)) > colW - 4)
      lv++;
  }
  const Lvl& L = LVL[lv];
  for (int i = 0; i < n; i++) {
    const WeatherDay& d = w.days[i + 1];
    int cx = x0 + colW * i + colW / 2;
    int wd = tu::weekdayMon0(tu::localDay(d.date + 3600));
    text::drawCenter(c, F_BODY_B, cx, TOP + 12, tu::WEEKDAY_SHORT[wd], C_BLACK);
    icon(c, d.code, true, cx, TOP + 39, 42);
    std::string hi = label(d.tmax, L.degSign), lo = label(d.tmin, L.degSign);
    int wh = text::width(L.hi, hi), wl = text::width(L.lo, lo);
    int sx = cx - (wh + 6 + wl) / 2;
    text::draw(c, L.hi, sx, TOP + 80, hi, C_RED);
    text::draw(c, L.lo, sx + wh + 6, TOP + 80, lo, C_BLUE);
    if (!isnan(d.pop)) {
      std::string p = fmt("%.0f%%", d.pop);
      int pw = text::width(F_SMALL, p);
      dropGlyph(c, cx - (pw + 11) / 2.0f, TOP + 97, 9, C_BLUE);
      text::draw(c, F_SMALL, cx - (pw + 11) / 2 + 11, TOP + 97, p, C_BLUE);
    }
  }
}

// next-24h temperature curve + rain probability bars
void drawChart(Canvas& c, const Model& m, int x0, int y0, int x1, int y1) {
  const Weather& w = m.weather;
  int i0 = -1;
  for (int i = 0; i < (int)w.hours.size(); i++)
    if (w.hours[i].t <= m.now) i0 = i;
  if (i0 < 0) i0 = 0;
  int n = 25;
  if (i0 + n > (int)w.hours.size()) n = (int)w.hours.size() - i0;
  if (n < 4) return;
  float step = (float)(x1 - x0) / (n - 1);
  float tmin = 1e9f, tmax = -1e9f;
  for (int i = 0; i < n; i++) {
    float t = w.hours[i0 + i].temp;
    if (isnan(t)) continue;
    tmin = fminf(tmin, t);
    tmax = fmaxf(tmax, t);
  }
  const bool hasTemp = tmin <= tmax;  // else no curve and no extremes (a flat "0°" would be made up)
  if (tmax - tmin < 4) { float mid = (tmax + tmin) / 2; tmin = mid - 2; tmax = mid + 2; }
  int ch = y1 - y0;
  // night shading: exactly from sunset to sunrise (hourly is_day only if the times are missing)
  const time_t tA = w.hours[i0].t, tB = w.hours[i0 + n - 1].t;
  auto xAt = [&](time_t t) { return x0 + step * (float)(t - tA) / 3600.0f; };
  struct Ev { time_t t; bool rise; };
  std::vector<Ev> sunEv;
  for (auto& d : w.days) {
    if (d.sunrise) sunEv.push_back({d.sunrise, true});
    if (d.sunset) sunEv.push_back({d.sunset, false});
  }
  auto shade = [&](float xa, float xb) {
    int a = (int)lroundf(fmaxf(xa, (float)x0)), b = (int)lroundf(fminf(xb, (float)x1));
    if (b > a) c.tint(a, y0, b - a, ch, C_BLACK, C_NONE, 2);
  };
  if (!sunEv.empty()) {
    time_t nightFrom = 0;  // 0 = night since before the window (no sunrise yet)
    bool night = !sunEv.front().rise ? false : true;
    for (auto& e : sunEv) {
      if (e.rise) { if (night) shade(nightFrom ? xAt(nightFrom) : x0 - 1, xAt(e.t)); night = false; }
      else { nightFrom = e.t; night = true; }
    }
    if (night) shade(xAt(nightFrom), x1 + 1);
  } else {
    for (int i = 0; i < n; i++)
      if (!w.hours[i0 + i].isDay) shade(x0 + step * (i - 0.5f), x0 + step * (i + 0.5f));
  }
  // rain probability
  for (int i = 0; i < n; i++) {
    const WeatherHour& h = w.hours[i0 + i];
    int xa = (int)(x0 + step * (i - 0.5f)), xb = (int)(x0 + step * (i + 0.5f));
    if (xa < x0) xa = x0;
    if (xb > x1) xb = x1;
    if (!isnan(h.pop) && h.pop > 0) {
      int bh = (int)lroundf(h.pop / 100.0f * (ch - 4));
      c.tint(xa + 1, y1 - bh, xb - xa - 2, bh, C_BLUE, C_NONE, 9);
      if (!isnan(h.precip) && h.precip >= 0.1f) c.fillRect(xa + 1, y1 - bh, xb - xa - 2, 2, C_BLUE);
    }
  }
  c.hline(x0, y1, x1 - x0, C_BLACK);
  // temperature curve (Catmull-Rom)
  auto py = [&](float t) { return y1 - 6 - (t - tmin) / (tmax - tmin) * (ch - 18); };
  auto T = [&](int i) { i = i < 0 ? 0 : (i >= n ? n - 1 : i); float t = w.hours[i0 + i].temp; return isnan(t) ? (tmin + tmax) / 2 : t; };
  float lx = x0, ly = py(T(0));
  for (int i = 0; hasTemp && i < n - 1; i++) {
    for (int k = 1; k <= 6; k++) {
      float u = k / 6.0f, u2 = u * u, u3 = u2 * u;
      float p0 = T(i - 1), p1 = T(i), p2 = T(i + 1), p3 = T(i + 2);
      float t = 0.5f * (2 * p1 + (-p0 + p2) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u2 + (-p0 + 3 * p1 - 3 * p2 + p3) * u3);
      float x = x0 + step * (i + u), y = py(t);
      c.thickLine(lx, ly, x, y, 3.2f, C_RED);
      lx = x; ly = y;
    }
  }
  // hour ticks every 3 h
  for (int i = 0; i < n; i++) {
    struct tm lt;
    localtime_r(&w.hours[i0 + i].t, &lt);
    if (lt.tm_hour % 3 == 0) {
      float x = x0 + step * i;
      c.vline((int)x, y1 + 1, 3, C_BLACK);
      if (x > x0 + 8 && x < x1 - 8) text::drawCenter(c, F_TINY, (int)x, y1 + 14, fmt("%02.0f", (double)lt.tm_hour), C_BLACK);
    }
  }
  // labels on white boxes. Sunset / sunrise first: they belong to the edges of the shading (top
  // edge, day side, else night side). The temperature extremes then make way: above the curve,
  // else below it, else a little to the side.
  struct Box { int x0, y0, x1, y1; };
  std::vector<Box> used;
  auto overlaps = [&](const Box& b) {
    for (auto& u : used)
      if (b.x0 < u.x1 && u.x0 < b.x1 && b.y0 < u.y1 && u.y0 < b.y1) return true;
    return false;
  };
  for (auto& e : sunEv) {
    if (e.t < tA || e.t > tB) continue;
    std::string s = tu::hhmm(e.t);
    int x = (int)lroundf(xAt(e.t)), tw = text::width(F_TINY_B, s);
    for (int side = 0; side < 2; side++) {
      bool right = e.rise == (side == 0);  // day side of a sunrise is to its right
      int lx = right ? x + 3 : x - 3 - tw;
      if (lx < x0 || lx + tw > x1) continue;
      Box b{lx - 1, y0, lx + tw + 1, y0 + 10};
      if (overlaps(b)) continue;
      c.fillRect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, C_WHITE);
      text::draw(c, F_TINY_B, lx, y0 + 8, s, C_BLACK);
      used.push_back(b);
      break;
    }
  }
  if (!hasTemp) return;
  int imax = 0, imin = 0;
  for (int i = 0; i < n; i++) { if (T(i) > T(imax)) imax = i; if (T(i) < T(imin)) imin = i; }
  auto label = [&](int i, bool above, uint8_t col) {
    std::string s = deg(T(i));
    int w2 = text::width(F_SMALL_B, s) / 2 + 2;
    auto place = [&](int dx, bool ab, int& x, int& y) {
      x = (int)(x0 + step * i) + dx;
      if (x - w2 < x0) x = x0 + w2;
      if (x + w2 > x1) x = x1 - w2;
      y = (int)py(T(i)) + (ab ? -6 : 16);
      if (y > y1 - 2) y = y1 - 2;
      if (y < y0 + 10) y = y0 + 10;
      return Box{x - w2 - 2, y - 10, x + w2 + 2, y + 2};
    };
    int x, y;
    Box b = place(0, above, x, y);
    static const int DX[] = {0, -28, 28, -56, 56};
    bool done = false;
    for (int pass = 0; pass < 2 && !done; pass++)    // the preferred side of the curve, then the other
      for (int dx : DX) {
        int tx, ty;
        Box t = place(dx, pass == 0 ? above : !above, tx, ty);
        if (!overlaps(t)) { b = t; x = tx; y = ty; done = true; break; }
      }
    c.fillRect(x - w2, y - 10, 2 * w2, 12, C_WHITE);
    text::drawCenter(c, F_SMALL_B, x, y, s, col);
    used.push_back(b);
  };
  label(imax, true, C_RED);
  if (imin != imax) label(imin, false, C_BLUE);
}

// calendar ---------------------------------------------------------------------
// "Heute  Mittwoch, 25. November 2026 ......... KW 48"  (today carries the full date)
// "Morgen  Do, 26. November ......................."
void dayHeader(Canvas& c, const Model& m, int x0, int hb, int w, int64_t day) {
  int64_t today = tu::localDay(m.now);
  bool isToday = day == today;
  int yy, mm, dd;
  tu::civilFromDays(day, yy, mm, dd);
  int wd = tu::weekdayMon0(day);
  std::string head = isToday ? "Heute" : day == today + 1 ? "Morgen" : tu::WEEKDAY[wd];
  int x = x0 + text::draw(c, F_TEXT_B, x0, hb, head, isToday ? C_RED : C_BLACK) + 8;
  int x1 = x0 + w;
  if (isToday) {
    std::string date = std::string(tu::WEEKDAY[wd]) + ", " + std::to_string(dd) + ". " + tu::MONTH[mm - 1] + " " +
                       std::to_string(yy);
    x += text::draw(c, F_BODY_B, x, hb, date, C_BLACK) + 8;
    x1 -= text::drawRight(c, F_SMALL, x1, hb, "KW " + std::to_string(tu::isoWeek(m.now)), C_BLACK) + 8;
  } else {
    std::string date = std::string(tu::WEEKDAY_SHORT[wd]) + ", " + std::to_string(dd) + ". " + tu::MONTH[mm - 1];
    x += text::draw(c, F_SMALL, x, hb, date, C_BLACK) + 8;
  }
  if (x1 > x) c.dottedHline(x, hb - 5, x1 - x, C_BLACK, 1, 3);
}

void drawCalendar(Canvas& c, const Model& m, int x0, int y0, int w, int y1) {
  int64_t today = tu::localDay(m.now);
  int y = y0;
  const int headH = 26, rowH = 23;
  if (!m.calOk) {
    dayHeader(c, m, x0, y + 17, w, today);
    text::draw(c, F_TEXT, x0, y + headH + 18, "Kalender nicht erreichbar", C_RED);
    return;
  }
  // collect visible events (skip ended ones)
  std::vector<const CalEvent*> ev;
  for (auto& e : m.events)
    if (e.end > m.now || (e.end == e.start && e.start >= m.now)) ev.push_back(&e);

  // "+ 3 weitere" when not everything fits: every row leaves room for it, except the last event
  const int noteH = 14;
  auto note = [&](int rest) {
    if (rest > 0) text::draw(c, F_SMALL_B, x0 + 62, y + 12, "+ " + std::to_string(rest) + " weitere", C_BLUE);
  };
  size_t i = 0;
  int64_t day = today;
  bool first = true;
  while (true) {
    // events of `day` (ongoing multi-day events appear on the first visible day)
    std::vector<const CalEvent*> todays;
    while (i < ev.size()) {
      int64_t d = tu::localDay(ev[i]->start);
      if (d < day) d = day;
      if (d != day) break;
      todays.push_back(ev[i]);
      i++;
    }
    bool isToday = day == today;
    if (todays.empty() && !isToday) {
      if (i >= ev.size()) break;
      day = tu::localDay(ev[i]->start) < day ? day : tu::localDay(ev[i]->start);
      continue;
    }
    bool lastDay = i >= ev.size();  // no events after this day's
    int limit = lastDay && todays.size() <= 1 ? y1 : y1 - noteH;
    if (y + (first ? 0 : 4) + headH + rowH > limit) {
      note((int)(todays.size() + (ev.size() - i)));
      return;
    }
    if (!first) y += 4;
    dayHeader(c, m, x0, y + 17, w, day);
    y += headH;
    first = false;
    if (todays.empty()) {
      text::draw(c, F_BODY, x0 + 62, y + 15, "Keine weiteren Termine", C_BLACK);
      y += rowH;
    }
    for (size_t k = 0; k < todays.size(); k++) {
      bool lastEvent = lastDay && k + 1 == todays.size();
      if (y + rowH > (lastEvent ? y1 : y1 - noteH)) {
        note((int)(todays.size() - k + (ev.size() - i)));
        return;
      }
      const CalEvent& e = *todays[k];
      int base = y + 16;
      int tx = x0 + 62;
      if (e.allDay) {
        c.fillRoundRect(x0, y + 3, 54, 17, 4, C_YELLOW);
        c.roundRect(x0, y + 3, 54, 17, 4, C_BLACK);
        int64_t endDay = tu::localDay(e.end - 1);
        std::string lab = endDay > day ? std::string("bis ") + tu::WEEKDAY_SHORT[tu::weekdayMon0(endDay)] : "ganztags";
        text::drawCenter(c, F_TINY, x0 + 27, y + 15, lab, C_BLACK);
      } else {
        bool running = e.start <= m.now;
        std::string t = running ? "bis" : tu::hhmm(e.start);
        if (running) {
          text::draw(c, F_SMALL, x0, base, "bis " + tu::hhmm(e.end), C_RED);
        } else {
          text::draw(c, F_BODY_B, x0, base, t, C_BLUE);
        }
      }
      int avail = x0 + w - tx;
      std::string title = text::ellipsize(F_TEXT, e.title, avail);
      int tw = text::draw(c, F_TEXT, tx, base + 1, title, C_BLACK);
      if (!e.location.empty() && tw + 24 < avail) {
        std::string loc = text::ellipsize(F_SMALL, e.location, avail - tw - 14);
        if (loc != "...") text::draw(c, F_SMALL, tx + tw + 10, base, loc, C_BLACK);
      }
      y += rowH;
    }
    day++;
    if (i >= ev.size() && day > today + 1) break;
  }
}

// news -----------------------------------------------------------------------
// One SRF story: photo, kicker, title, lead. The type is the largest in which title and lead
// fit completely; for that the photo may be cropped flatter (down to PHOTO_MIN). Only if even
// the smallest type does not fit is the lead cut with "...".
void drawNews(Canvas& c, const Model& m, int x0, int y0, int w, int y1) {
  if (!m.newsOk) {
    text::draw(c, F_TEXT, x0, y0 + 20, "News nicht erreichbar", C_RED);
    return;
  }
  const NewsItem& n = m.news;
  struct Style { const uint8_t *title, *lead; int lhT, lhB, gap; };  // line heights, gap title/lead
  static const Style STYLES[] = {
      {F_HEAD, F_TEXT, 23, 20, 6}, {F_TEXT_B, F_TEXT, 19, 20, 6}, {F_TEXT_B, F_BODY, 19, 16, 4}};
  const int nStyles = sizeof STYLES / sizeof STYLES[0];
  const int kickerH = n.kicker.empty() ? 0 : 17;
  const bool photo = m.photo.rgb != nullptr;
  int s = 0, photoH = photo ? PHOTO_H : 0;
  std::vector<std::string> tl, ll;
  for (; s < nStyles; s++) {
    const Style& st = STYLES[s];
    tl = text::wrap(st.title, n.title, w, 99);
    ll = text::wrap(st.lead, n.lead, w, 99);
    if (tl.size() > 4) continue;
    int need = kickerH + (int)tl.size() * st.lhT + st.gap + (int)ll.size() * st.lhB;
    int room = y1 - y0 - (photo ? 6 : 24) - need;  // what is left for the photo
    if (!photo && room >= 0) break;
    if (photo && room >= PHOTO_MIN) { photoH = std::min(PHOTO_H, room); break; }
  }
  if (s == nStyles) {  // nothing fits completely: smallest type, flattest photo, lead cut below
    s = nStyles - 1;
    tl = text::wrap(STYLES[s].title, n.title, w, 4);
    if (photo) photoH = PHOTO_MIN;
  }
  const Style& st = STYLES[s];

  int y = y0;
  if (photo) {
    dither::photo(c, x0, y, w, photoH, m.photo.rgb, m.photo.w, m.photo.h);
    int bw = text::width(F_SMALL_B, "SRF NEWS") + 12;
    c.fillRect(x0, y + photoH - 18, bw, 18, C_RED);
    text::draw(c, F_SMALL_B, x0 + 6, y + photoH - 5, "SRF NEWS", C_WHITE);
    y += photoH + 6;
  } else {
    c.fillRect(x0, y, text::width(F_SMALL_B, "SRF NEWS") + 12, 18, C_RED);
    text::draw(c, F_SMALL_B, x0 + 6, y + 13, "SRF NEWS", C_WHITE);
    y += 24;
  }
  if (kickerH) {
    text::draw(c, F_SMALL_B, x0, y + 12, text::ellipsize(F_SMALL_B, n.kicker, w), C_RED);
    y += kickerH;
  }
  for (auto& l : tl) { y += st.lhT; text::draw(c, st.title, x0, y + text::descent(st.title) - 1, l, C_BLACK); }
  y += st.gap;
  int maxLead = (y1 - y) / st.lhB;
  if (maxLead <= 0) return;
  if ((int)ll.size() > maxLead) ll = text::wrap(st.lead, n.lead, w, maxLead);
  for (auto& l : ll) { y += st.lhB; text::draw(c, st.lead, x0, y + text::descent(st.lead) - 1, l, C_BLACK); }
}

// price as printed by the station: "1.75" or "1.759" (no trailing zero)
std::string chf(float v) {
  std::string s = fmt("%.3f", v);
  if (s.back() == '0') s.pop_back();
  return s;
}

// green tick / red cross for the fuel verdict, 11 px wide, y = baseline
void tick(Canvas& c, int x, int y, uint8_t col) {
  c.thickLine(x + 1, y - 5, x + 4, y - 1.5f, 2.2f, col);
  c.thickLine(x + 4, y - 1.5f, x + 10, y - 9, 2.2f, col);
}
void cross(Canvas& c, int x, int y, uint8_t col) {
  c.thickLine(x + 2, y - 9, x + 9, y - 1, 2.2f, col);
  c.thickLine(x + 9, y - 9, x + 2, y - 1, 2.2f, col);
}

void drawFooter(Canvas& c, const Model& m) {
  c.hline(M, FOOT_Y, 800 - 2 * M, C_BLACK);
  const int y = 473;
  // right: status, battery, time of the update
  int rx = 800 - M - text::drawRight(c, F_SMALL, 800 - M, y, "Stand " + tu::hhmm(m.now), C_BLACK);
  if (m.batteryPct >= 0 || m.usbPower) {
    battery(c, rx - 34, y, m.batteryPct, m.usbPower);
    rx -= 34;
    if (m.batteryPct >= 0) rx -= 4 + text::drawRight(c, F_SMALL, rx - 4, y, std::to_string(m.batteryPct) + "%", C_BLACK);
  }
  if (!m.status.empty()) rx -= 8 + text::drawRight(c, F_SMALL_B, rx - 8, y, m.status, C_RED);

  // left: groups of runs (text in a font and colour, or a glyph), separated by a middle dot
  enum { TXT, TICK, CROSS };
  struct Run { const uint8_t* f; std::string s; uint8_t col = C_BLACK; int kind = TXT; };
  using Group = std::vector<Run>;
  auto runW = [](const Run& r) { return r.kind == TXT ? text::width(r.f, r.s) : 15; };
  const std::string SEP = "   \xC2\xB7   ";
  std::vector<Group> groups;
  if (!isnan(m.indoorTemp)) {
    std::string s = "Innen " + fmt("%.1f", m.indoorTemp) + "\xC2\xB0";
    if (!isnan(m.indoorHum)) s += "  " + fmt("%.0f%%", m.indoorHum);
    groups.push_back({{F_SMALL, s}});
  }
  // "Benzin: Villoel 1.75, Ø Schweiz 1.83 Fr./l   ✓ Hinfahren lohnt ab 33 l"
  // prices bold so they compare at a glance; the verdict green or red
  float be = fuel::breakEvenLitres(m.fuelPrice, m.fuelAvg, m.fuelDetourKm, m.fuelL100km);
  auto fuelGroup = [&](int level) {  // 0 = full, 1 = compact prices, 2 = also shorter verdict
    Group g;
    g.push_back({F_SMALL, m.fuelLabel + ": "});
    if (!isnan(m.fuelPrice)) { g.push_back({F_SMALL, m.fuelStation + " "}); g.push_back({F_SMALL_B, chf(m.fuelPrice)}); }
    if (!isnan(m.fuelPrice) && !isnan(m.fuelAvg)) g.push_back({F_SMALL, ", "});
    if (!isnan(m.fuelAvg)) {
      g.push_back({F_SMALL, level == 0 ? "\xC3\x98 Schweiz " : "\xC3\x98 CH "});
      g.push_back({F_SMALL_B, chf(m.fuelAvg)});
    }
    if (level == 0) g.push_back({F_SMALL, " Fr./l"});
    if (!isnan(be)) {
      bool worth = be <= m.fuelFillLitres;
      std::string what = level < 2 ? "Hinfahren lohnt" : "lohnt";
      std::string verdict = isinf(be) ? what + " nicht"
                            : worth   ? what + " ab " + fmt("%.0f", ceilf(be)) + " l"
                                      : what + " erst ab " + fmt("%.0f", ceilf(be)) + " l";
      g.push_back({F_SMALL, "   "});
      g.push_back({nullptr, "", worth ? C_GREEN : C_RED, worth ? TICK : CROSS});
      g.push_back({F_SMALL_B, verdict, worth ? C_GREEN : C_RED});
    }
    return g;
  };
  auto width = [&](const std::vector<Group>& gs) {
    int w = 0;
    for (size_t i = 0; i < gs.size(); i++) {
      if (i) w += text::width(F_SMALL, SEP);
      for (auto& r : gs[i]) w += runW(r);
    }
    return w;
  };
  if (!isnan(m.fuelPrice) || !isnan(m.fuelAvg)) {
    groups.push_back(fuelGroup(0));
    for (int level = 1; level <= 2 && M + width(groups) > rx - 28; level++) groups.back() = fuelGroup(level);
  }
  int x = M;
  for (size_t i = 0; i < groups.size(); i++) {
    if (i) x += text::draw(c, F_SMALL, x, y, SEP, C_BLACK);
    for (auto& r : groups[i]) {
      if (r.kind == TICK) tick(c, x, y, r.col);
      else if (r.kind == CROSS) cross(c, x, y, r.col);
      else text::draw(c, r.f, x, y, r.s, r.col);
      x += runW(r);
    }
  }
}

}  // namespace

void render(Canvas& c, const Model& m) {
  c.fill(C_WHITE);
  // weather across the top: now + next 24 h on the left, the next 4 days on the right
  if (m.weather.ok) {
    drawNow(c, m, LEFT_X, LEFT_X1);
    drawChart(c, m, LEFT_X + 4, CHART_Y0, LEFT_X1 - 4, CHART_Y1);
    drawForecast(c, m, RIGHT_X, 800 - M);
  } else {
    text::draw(c, F_TEXT, LEFT_X, TOP + 40, "Wetter nicht erreichbar", C_RED);
  }
  c.fillRect(LEFT_X, WX_H, LEFT_X1 - LEFT_X, 2, C_BLACK);
  c.fillRect(RIGHT_X, FC_H, 800 - M - RIGHT_X, 2, C_BLACK);
  c.vline(RULE_X, TOP, FOOT_Y - TOP - 8, C_BLACK);
  // below: calendar on the left, SRF story on the right
  drawCalendar(c, m, LEFT_X, CAL_Y, LEFT_X1 - LEFT_X, FOOT_Y - 4);
  drawNews(c, m, RIGHT_X, NEWS_Y, RIGHT_W, FOOT_Y - 4);
  drawFooter(c, m);
}

void weatherIcon(Canvas& c, int code, bool day, float cx, float cy, float s) { icon(c, code, day, cx, cy, s); }

void renderNotice(Canvas& c, const char* title, const char* body) {
  c.fill(C_WHITE);
  int y = 214;
  text::drawCenter(c, F_TEXT_B, 400, y, title, C_BLACK);
  y += 26;
  for (auto& l : text::wrap(F_BODY, body, 440, 4)) { text::drawCenter(c, F_BODY, 400, y, l, C_BLACK); y += 18; }
}

void renderMessage(Canvas& c, const char* title, const char* body) {
  c.fill(C_WHITE);
  c.fillRect(0, 0, 800, 8, C_RED);
  text::draw(c, F_HEAD, 40, 80, title, C_BLACK);
  int y = 120;
  for (auto& l : text::wrap(F_TEXT, body, 720, 12)) { text::draw(c, F_TEXT, 40, y, l, C_BLACK); y += 26; }
}

}  // namespace layout
