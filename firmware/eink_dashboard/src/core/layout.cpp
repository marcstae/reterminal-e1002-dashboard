#include "layout.h"
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <functional>
#include <string>
#include "dither.h"
#include "text.h"
#include "timeutil.h"
#include "weather.h"

namespace layout {
namespace {

// ---------------------------------------------------------------- geometry
// Two columns above a full-width footer:
//   left  (LEFT_X .. LEFT_X1): weather band, below it the calendar (with today's date)
//   right (NEWS_X .. 800-M)  : one SRF story over the full height
const int M = 16;                      // outer margin
const int FOOT_Y = 456;                // footer line
const int LEFT_X = M, LEFT_X1 = 488;   // left column
const int NEWS_X = 516, NEWS_W = 800 - M - NEWS_X;
const int RULE_X = (LEFT_X1 + NEWS_X) / 2;  // column rule, centred in the gutter
const int WX_H = 190;                  // weather band height (rule below it)
const int CAL_Y = WX_H + 12;           // calendar start
const int FC_X = 274;                  // 4-day forecast starts here (right half of the weather band)
const int PHOTO_H = NEWS_W * 9 / 16;   // SRF teaser images are 16:9

// fonts
#define F_TINY u8g2_font_helvR08_tf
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
// current conditions; x1 = where the forecast starts
void drawNow(Canvas& c, const Model& m, int x0, int x1) {
  const Weather& w = m.weather;
  icon(c, w.code, w.isDay, x0 + 38, 60, 78);
  int tx = x0 + 84;
  // temperature with the feels-like value beside it; a size smaller for "-13°" so both fit
  std::string t = deg(w.temp), feels = deg(w.feels);
  int fw = std::max(text::width(F_SMALL, "gefühlt"), text::width(F_TEXT_B, feels));
  const uint8_t* tf = tx + text::width(F_BIG, t) + 6 + fw <= x1 - 10 ? F_BIG : F_BIG_S;
  int tw = text::draw(c, tf, tx, 86, t, C_BLACK);
  text::draw(c, F_SMALL, tx + tw + 6, 46, "gefühlt", C_BLACK);
  text::draw(c, F_TEXT_B, tx + tw + 6, 68, feels, C_BLACK);
  // description under the temperature; if too long there, it starts under the icon instead
  std::string desc = weather::describe(w.code, w.isDay);
  int dx = text::width(F_TEXT_B, desc) <= x1 - 10 - tx ? tx : x0 + 4;
  const uint8_t* df = text::width(F_TEXT_B, desc) <= x1 - 10 - dx ? F_TEXT_B : F_BODY_B;
  text::draw(c, df, dx, 112, text::ellipsize(df, desc, x1 - 10 - dx), C_BLACK);

  // today's range, rain, wind
  int y = 138, x = x0 + 4;
  if (!w.days.empty()) {
    const WeatherDay& d = w.days[0];
    arrowUp(c, x, y - 1, 9, C_RED);
    x += 13 + text::draw(c, F_BODY_B, x + 13, y, deg(d.tmax), C_BLACK) + 10;
    arrowDown(c, x, y - 1, 9, C_BLUE);
    x += 13 + text::draw(c, F_BODY_B, x + 13, y, deg(d.tmin), C_BLACK) + 14;
    dropGlyph(c, x, y + 1, 13, C_BLUE);
    x += 15 + text::draw(c, F_BODY_B, x + 15, y, isnan(d.pop) ? "-" : fmt("%.0f%%", d.pop), C_BLACK) + 14;
  }
  windGlyph(c, x, y, 13, C_BLACK);
  text::draw(c, F_BODY_B, x + 18, y, isnan(w.wind) ? "-" : fmt("%.0f km/h", w.wind), C_BLACK);
}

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
    while (lv < 2 && text::width(LVL[lv].hi, label(d.tmax, LVL[lv].degSign)) + 5 +
                         text::width(LVL[lv].lo, label(d.tmin, LVL[lv].degSign)) > colW - 3)
      lv++;
  }
  const Lvl& L = LVL[lv];
  for (int i = 0; i < n; i++) {
    const WeatherDay& d = w.days[i + 1];
    int cx = x0 + colW * i + colW / 2;
    int wd = tu::weekdayMon0(tu::localDay(d.date + 3600));
    text::drawCenter(c, F_BODY_B, cx, 28, tu::WEEKDAY_SHORT[wd], C_BLACK);
    icon(c, d.code, true, cx, 58, 44);
    std::string hi = label(d.tmax, L.degSign), lo = label(d.tmin, L.degSign);
    int wh = text::width(L.hi, hi), wl = text::width(L.lo, lo);
    int sx = cx - (wh + 5 + wl) / 2;
    text::draw(c, L.hi, sx, 102, hi, C_RED);
    text::draw(c, L.lo, sx + wh + 5, 102, lo, C_BLUE);
    if (!isnan(d.pop) && d.pop >= 10) {
      std::string p = fmt("%.0f%%", d.pop);
      int pw = text::width(F_SMALL, p);
      dropGlyph(c, cx - (pw + 11) / 2.0f, 120, 9, C_BLUE);
      text::draw(c, F_SMALL, cx - (pw + 11) / 2 + 11, 120, p, C_BLUE);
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
  if (tmax - tmin < 4) { float mid = (tmax + tmin) / 2; tmin = mid - 2; tmax = mid + 2; }
  int ch = y1 - y0;
  // night shading + rain probability
  for (int i = 0; i < n; i++) {
    const WeatherHour& h = w.hours[i0 + i];
    int xa = (int)(x0 + step * (i - 0.5f)), xb = (int)(x0 + step * (i + 0.5f));
    if (xa < x0) xa = x0;
    if (xb > x1) xb = x1;
    if (!h.isDay) c.tint(xa, y0, xb - xa, ch, C_BLACK, C_NONE, 2);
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
  for (int i = 0; i < n - 1; i++) {
    for (int k = 1; k <= 6; k++) {
      float u = k / 6.0f, u2 = u * u, u3 = u2 * u;
      float p0 = T(i - 1), p1 = T(i), p2 = T(i + 1), p3 = T(i + 2);
      float t = 0.5f * (2 * p1 + (-p0 + p2) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u2 + (-p0 + 3 * p1 - 3 * p2 + p3) * u3);
      float x = x0 + step * (i + u), y = py(t);
      c.thickLine(lx, ly, x, y, 3.2f, C_RED);
      lx = x; ly = y;
    }
  }
  // labels: hours and the extremes
  for (int i = 0; i < n; i++) {
    struct tm lt;
    localtime_r(&w.hours[i0 + i].t, &lt);
    if (lt.tm_hour % 3 == 0) {
      float x = x0 + step * i;
      c.vline((int)x, y1 + 1, 3, C_BLACK);
      if (x > x0 + 8 && x < x1 - 8) text::drawCenter(c, F_TINY, (int)x, y1 + 14, fmt("%02.0f", (double)lt.tm_hour), C_BLACK);
    }
  }
  int imax = 0, imin = 0;
  for (int i = 0; i < n; i++) { if (T(i) > T(imax)) imax = i; if (T(i) < T(imin)) imin = i; }
  auto label = [&](int i, bool above, uint8_t col) {
    std::string s = deg(T(i));
    int x = (int)(x0 + step * i), w2 = text::width(F_SMALL_B, s) / 2 + 2;
    if (x - w2 < x0) x = x0 + w2;
    if (x + w2 > x1) x = x1 - w2;
    int y = (int)py(T(i)) + (above ? -6 : 16);
    if (y > y1 - 2) y = y1 - 2;
    if (y < y0 + 10) y = y0 + 10;
    c.fillRect(x - w2, y - 10, 2 * w2, 12, C_WHITE);
    text::drawCenter(c, F_SMALL_B, x, y, s, col);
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

  size_t i = 0;
  int64_t day = today;
  bool first = true;
  int shown = 0;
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
    if (y + headH + rowH > y1) break;
    if (!first) y += 4;
    dayHeader(c, m, x0, y + 17, w, day);
    y += headH;
    first = false;
    if (todays.empty()) {
      text::draw(c, F_BODY, x0 + 62, y + 15, "Keine weiteren Termine", C_BLACK);
      y += rowH;
    }
    for (size_t k = 0; k < todays.size(); k++) {
      if (y + rowH > y1) {
        int rest = (int)(todays.size() - k);
        for (size_t j = i; j < ev.size(); j++) rest++;
        text::draw(c, F_SMALL_B, x0 + 62, y + 12, "+ " + std::to_string(rest) + " weitere", C_BLUE);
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
      shown++;
    }
    day++;
    if (i >= ev.size() && day > today + 1) break;
  }
  if (shown == 0 && ev.empty()) {
    // nothing at all in the window
  }
}

// news -----------------------------------------------------------------------
// Whatever room the story leaves: the next headlines of the rotation, each one
// whole (cut with "..." after two lines) or not at all.
void drawMoreHeadlines(Canvas& c, const Model& m, int x0, int y, int w, int y1) {
  const int lh = 16, gap = 5, indent = 10;
  std::vector<std::vector<std::string>> items;
  int need = 22;  // rule + label
  for (auto& h : m.moreHeadlines) {
    auto lines = text::wrap(F_BODY, h, w - indent, 2);
    int add = (items.empty() ? 0 : gap) + (int)lines.size() * lh;
    if (need + add > y1 - y) break;
    need += add;
    items.push_back(lines);
  }
  if (items.empty()) return;
  c.hline(x0, y, w, C_BLACK);
  text::draw(c, F_SMALL_B, x0, y + 17, "Weitere Meldungen", C_BLACK);
  y += 22;
  for (size_t i = 0; i < items.size(); i++) {
    if (i) y += gap;
    c.fillRect(x0, y + 6, 4, 4, C_RED);
    for (auto& l : items[i]) { y += lh; text::draw(c, F_BODY, x0 + indent, y - 4, l, C_BLACK); }
  }
}

void drawNews(Canvas& c, const Model& m, int x0, int y0, int w, int y1) {
  if (!m.newsOk) {
    text::draw(c, F_TEXT, x0, y0 + 20, "News nicht erreichbar", C_RED);
    return;
  }
  const NewsItem& n = m.news;
  int y = y0;
  if (m.photo.rgb) {
    dither::photo(c, x0, y, w, PHOTO_H, m.photo.rgb, m.photo.w, m.photo.h);
    // "SRF" badge
    int bw = text::width(F_SMALL_B, "SRF NEWS") + 12;
    c.fillRect(x0, y + PHOTO_H - 18, bw, 18, C_RED);
    text::draw(c, F_SMALL_B, x0 + 6, y + PHOTO_H - 5, "SRF NEWS", C_WHITE);
    y += PHOTO_H + 6;
  } else {
    c.fillRect(x0, y, text::width(F_SMALL_B, "SRF NEWS") + 12, 18, C_RED);
    text::draw(c, F_SMALL_B, x0 + 6, y + 13, "SRF NEWS", C_WHITE);
    y += 24;
  }
  if (!n.kicker.empty()) {
    text::draw(c, F_SMALL_B, x0, y + 12, text::ellipsize(F_SMALL_B, n.kicker, w), C_RED);
    y += 17;
  }
  // Largest type that shows title and lead completely; otherwise the smaller one, cut with "...".
  struct Style { const uint8_t *title, *lead; int lhT, lhB, gap; };  // line heights, gap title/lead
  static const Style STYLES[] = {
      {F_HEAD, F_TEXT, 23, 20, 6}, {F_TEXT_B, F_TEXT, 19, 20, 6}, {F_TEXT_B, F_BODY, 19, 16, 4}};
  const int nStyles = sizeof STYLES / sizeof STYLES[0];
  for (int s = 0; s < nStyles; s++) {
    const Style& st = STYLES[s];
    auto tl = text::wrap(st.title, n.title, w, 99);
    auto ll = text::wrap(st.lead, n.lead, w, 99);
    int need = (int)tl.size() * st.lhT + st.gap + (int)ll.size() * st.lhB;
    bool last = s == nStyles - 1;
    if ((need > y1 - y || tl.size() > 4) && !last) continue;
    if (tl.size() > 4) tl = text::wrap(st.title, n.title, w, 4);
    for (auto& l : tl) { y += st.lhT; text::draw(c, st.title, x0, y + text::descent(st.title) - 1, l, C_BLACK); }
    y += st.gap;
    int maxLead = (y1 - y) / st.lhB;
    if (maxLead <= 0) break;
    if ((int)ll.size() > maxLead) ll = text::wrap(st.lead, n.lead, w, maxLead);
    for (auto& l : ll) { y += st.lhB; text::draw(c, st.lead, x0, y + text::descent(st.lead) - 1, l, C_BLACK); }
    break;
  }
  drawMoreHeadlines(c, m, x0, y + 14, w, y1);
}

// price as printed by the station: "1.75" or "1.759" (no trailing zero)
std::string chf(float v) {
  std::string s = fmt("%.3f", v);
  if (s.back() == '0') s.pop_back();
  return s;
}

void drawFooter(Canvas& c, const Model& m) {
  c.hline(M, FOOT_Y, 800 - 2 * M, C_BLACK);
  int y = 474;
  std::vector<std::string> items;
  if (!isnan(m.indoorTemp)) {
    std::string s = "Innen " + fmt("%.1f", m.indoorTemp) + "\xC2\xB0";
    if (!isnan(m.indoorHum)) s += "  " + fmt("%.0f%%", m.indoorHum);
    items.push_back(s);
  }
  if (m.weather.ok && !m.weather.days.empty() && m.weather.days[0].sunrise)
    items.push_back("Sonne " + tu::hhmm(m.weather.days[0].sunrise) + " - " + tu::hhmm(m.weather.days[0].sunset));
  if (!isnan(m.fuelPrice)) items.push_back(m.fuelLabel + " " + chf(m.fuelPrice) + " Fr./l");
  std::string left;
  for (auto& it : items) left += (left.empty() ? "" : "   \xC2\xB7   ") + it;
  text::draw(c, F_SMALL, M, y, left, C_BLACK);
  std::string right = "Stand " + tu::hhmm(m.now);
  int rw = text::drawRight(c, F_SMALL, 800 - M, y, right, C_BLACK);
  int bx = 800 - M - rw - 34;
  if (m.batteryPct >= 0 || m.usbPower) {
    battery(c, bx, y, m.batteryPct, m.usbPower);
    if (m.batteryPct >= 0) text::drawRight(c, F_SMALL, bx - 4, y, std::to_string(m.batteryPct) + "%", C_BLACK);
    bx -= 44;
  }
  if (!m.status.empty()) text::drawRight(c, F_SMALL_B, bx - 6, y, m.status, C_RED);
}

}  // namespace

void render(Canvas& c, const Model& m) {
  c.fill(C_WHITE);
  // left column: weather band, then calendar
  if (m.weather.ok) {
    drawNow(c, m, LEFT_X, FC_X);
    drawForecast(c, m, FC_X, LEFT_X1);
    drawChart(c, m, LEFT_X + 4, 148, LEFT_X1 - 4, 176);
  } else {
    text::draw(c, F_TEXT, LEFT_X, 60, "Wetter nicht erreichbar", C_RED);
  }
  c.fillRect(LEFT_X, WX_H, LEFT_X1 - LEFT_X, 2, C_BLACK);
  drawCalendar(c, m, LEFT_X, CAL_Y, LEFT_X1 - LEFT_X, FOOT_Y - 4);
  // right column: news over the full height
  c.vline(RULE_X, M, FOOT_Y - M - 8, C_BLACK);
  drawNews(c, m, NEWS_X, M, NEWS_W, FOOT_Y - 4);
  drawFooter(c, m);
}

void weatherIcon(Canvas& c, int code, bool day, float cx, float cy, float s) { icon(c, code, day, cx, cy, s); }

void renderMessage(Canvas& c, const char* title, const char* body) {
  c.fill(C_WHITE);
  c.fillRect(0, 0, 800, 8, C_RED);
  text::draw(c, F_HEAD, 40, 80, title, C_BLACK);
  int y = 120;
  for (auto& l : text::wrap(F_TEXT, body, 720, 12)) { text::draw(c, F_TEXT, 40, y, l, C_BLACK); y += 26; }
}

}  // namespace layout
