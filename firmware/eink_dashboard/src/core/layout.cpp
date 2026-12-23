#include "layout.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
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
// Rounded tiles on black (a "bento" grid), 8 px outer margin and gutters:
//   date | weather now          | SRF story (photo, kicker, title, lead)
//   next 24 hours               |
//   agenda          | next days | fuel (green / red: does the trip pay off?)
//   status line on black: indoor climate, who is home, data state, battery, time of the update
const int M = 8, G = 8;                  // outer margin, gutter
const int R_TILE = 10;                   // tile corner radius
const int ROW1_Y = M, ROW1_H = 124;      // date, weather now
const int ROW2_Y = ROW1_Y + ROW1_H + G, ROW2_H = 82;  // 24-hour chart
const int ROW3_Y = ROW2_Y + ROW2_H + G, ROW3_H = 222;  // agenda, next days
const int LEFT_X1 = 512;                 // right edge of the left tiles
const int NEWS_X = LEFT_X1 + G, NEWS_W = 800 - M - NEWS_X;
const int NEWS_H = 364;                  // SRF tile, the fuel tile below fills the rest
const int DATE_W = 132;
const int STATUS_Y = 472;                // baseline of the status line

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
#define F_BIG_XS u8g2_font_logisoso38_tf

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
// ---------------------------------------------------------------- tiles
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

// ---------------------------------------------------------------- tile helpers
std::string upper(std::string s) {  // ASCII and German umlauts in UTF-8
  for (size_t i = 0; i < s.size(); i++) {
    unsigned char ch = s[i];
    if (ch == 0xC3 && i + 1 < s.size()) {
      unsigned char n = s[i + 1];
      if (n == 0xA4 || n == 0xB6 || n == 0xBC) s[i + 1] = (char)(n - 0x20);
      i++;
    } else {
      s[i] = (char)toupper(ch);
    }
  }
  return s;
}

// big temperature with a drawn degree ring; returns the width (x far left = measure only)
int bigTemp(Canvas& c, const uint8_t* font, int x, int base, float v, uint8_t col) {
  if (isnan(v)) return text::draw(c, font, x, base, "-", col);
  int r = (int)lroundf(v);
  int w = text::draw(c, font, x, base, std::to_string(r == 0 ? 0 : r), col);
  int a = text::ascent(font);
  float rad = fmaxf(3.0f, a * 0.11f), th = fmaxf(2.0f, a * 0.045f);
  c.ring(x + w + rad + a * 0.04f, base - a + rad, rad, th, col);
  return (int)(w + 2 * rad + a * 0.06f);
}

void tile(Canvas& c, int x, int y, int w, int h, uint8_t fill) { c.fillRoundRect(x, y, w, h, R_TILE, fill); }

// paint the outside of the top corners of a rectangle (the photo) in the background colour
void roundTopCorners(Canvas& c, int x, int y, int w, int r, uint8_t bg) {
  for (int j = 0; j < r; j++)
    for (int i = 0; i < r; i++) {
      float dx = r - i - 0.5f, dy = r - j - 0.5f;
      if (dx * dx + dy * dy <= (float)r * r) continue;
      c.pixel(x + i, y + j, bg);
      c.pixel(x + w - 1 - i, y + j, bg);
    }
}

std::string shortDate(int64_t day) {  // "Mo 30.11."
  int y, mo, d;
  tu::civilFromDays(day, y, mo, d);
  char b[24];
  snprintf(b, sizeof b, "%s %d.%d.", tu::WEEKDAY_SHORT[tu::weekdayMon0(day)], d, mo);
  return b;
}

// ---------------------------------------------------------------- tiles
void drawDateTile(Canvas& c, const Model& m) {
  struct tm lt;
  localtime_r(&m.now, &lt);
  int64_t today = tu::localDay(m.now);
  tile(c, M, ROW1_Y, DATE_W, ROW1_H, C_RED);
  text::draw(c, F_BIG, M + 10, ROW1_Y + 70, std::to_string(lt.tm_mday), C_WHITE);
  text::draw(c, F_SMALL_B, M + 12, ROW1_Y + 94, upper(tu::WEEKDAY[tu::weekdayMon0(today)]), C_WHITE);
  text::draw(c, F_TINY_B, M + 12, ROW1_Y + 112,
             upper(tu::MONTH[lt.tm_mon]) + "  KW " + std::to_string(tu::isoWeek(m.now)), C_WHITE);
}

// weather now: icon, temperature, feels-like, description; to the right today's max / min / rain / wind
void drawWeatherTile(Canvas& c, const Model& m) {
  const Weather& w = m.weather;
  const int x0 = M + DATE_W + G, LX = LEFT_X1 - 140;  // LX: max / min / rain / wind list
  const uint8_t ink = C_BLACK;
  tile(c, x0, ROW1_Y, LEFT_X1 - x0, ROW1_H, C_WHITE);
  if (!w.ok) {
    text::draw(c, F_TEXT, x0 + 12, ROW1_Y + 40, "Wetter nicht erreichbar", C_RED);
    return;
  }
  icon(c, w.code, w.isDay, x0 + 46, ROW1_Y + 58, 66);
  // temperature, one or two sizes smaller for "-13°" / "-24°" so "gefühlt" still fits before the list
  std::string feels = deg(w.feels);
  int fw = std::max(text::width(F_SMALL, "gefühlt"), text::width(F_TEXT_B, feels));
  const int tx = x0 + 86;
  const uint8_t* tf = F_BIG;
  for (const uint8_t* f : {F_BIG, F_BIG_S, F_BIG_XS}) {
    tf = f;
    if (tx + bigTemp(c, f, -1000, 0, w.temp, ink) + 6 + fw <= LX - 8) break;
  }
  int tw = bigTemp(c, tf, tx, ROW1_Y + 82, w.temp, ink);
  text::draw(c, F_SMALL, tx + tw + 6, ROW1_Y + 42, "gefühlt", ink);
  text::draw(c, F_TEXT_B, tx + tw + 6, ROW1_Y + 64, feels, ink);
  text::draw(c, F_TEXT_B, x0 + 12, ROW1_Y + 114, weather::describe(w.code, w.isDay), ink);
  // today: symbol, label, value
  const WeatherDay* d = w.days.empty() ? nullptr : &w.days[0];
  const char* k[] = {"Max", "Min", "Regen", "Wind"};
  std::string v[] = {d ? deg(d->tmax) : "-", d ? deg(d->tmin) : "-",
                     d && !isnan(d->pop) ? fmt("%.0f%%", d->pop) : "-", isnan(w.wind) ? "-" : fmt("%.0f km/h", w.wind)};
  for (int i = 0; i < 4; i++) {
    int y = ROW1_Y + 30 + 23 * i;
    if (i == 0) arrowUp(c, LX + 1, y - 1, 11, C_RED);
    if (i == 1) arrowDown(c, LX + 1, y - 1, 11, C_BLUE);
    if (i == 2) dropGlyph(c, LX, y + 1, 14, C_BLUE);
    if (i == 3) windGlyph(c, LX, y, 14, ink);
    int lw = text::draw(c, F_BODY, LX + 20, y, k[i], ink);
    // a value too wide for its row ("123 km/h") is set a size smaller
    const uint8_t* vf = LX + 20 + lw + 8 + text::width(F_BODY_B, v[i]) <= LEFT_X1 - 12 ? F_BODY_B : F_SMALL_B;
    text::drawRight(c, vf, LEFT_X1 - 12, y, v[i], ink);
  }
}

// the next 24 hours, 9 px air above the curve and below the hour labels
void drawChartTile(Canvas& c, const Model& m) {
  tile(c, M, ROW2_Y, LEFT_X1 - M, ROW2_H, C_WHITE);
  if (m.weather.ok) drawChart(c, m, M + 12, ROW2_Y + 9, LEFT_X1 - 12, ROW2_Y + 59);
}

// next 4 days: icon, weekday, max / min. Exactly as wide as its content (the same margin
// right of the lowest temperature as left of the icon); returns its left edge.
int drawForecastTile(Canvas& c, const Model& m) {
  const Weather& w = m.weather;
  int n = std::min(4, (int)w.days.size() - 1), cw = 0;
  for (int i = 0; w.ok && i < n; i++) {
    const WeatherDay& fd = w.days[i + 1];
    cw = std::max(cw, text::width(F_TEXT_B, tu::WEEKDAY_SHORT[tu::weekdayMon0(tu::localDay(fd.date + 3600))]));
    cw = std::max(cw, text::width(F_TEXT_B, deg(fd.tmax)) + 6 + text::width(F_TEXT, deg(fd.tmin)));
  }
  if (!w.ok || n <= 0) cw = 60;
  const int fx = LEFT_X1 - (58 + cw + 9);
  tile(c, fx, ROW3_Y, LEFT_X1 - fx, ROW3_H, C_WHITE);
  for (int i = 0; w.ok && i < n; i++) {
    const WeatherDay& fd = w.days[i + 1];
    int y = ROW3_Y + 8 + 53 * i;
    icon(c, fd.code, true, fx + 28, y + 22, 40);
    int wd = tu::weekdayMon0(tu::localDay(fd.date + 3600));
    text::draw(c, F_TEXT_B, fx + 58, y + 19, tu::WEEKDAY_SHORT[wd], C_BLACK);
    int hw = text::draw(c, F_TEXT_B, fx + 58, y + 42, deg(fd.tmax), C_RED);
    text::draw(c, F_TEXT, fx + 64 + hw, y + 42, deg(fd.tmin), C_BLUE);
  }
  return fx;
}

// Agenda. Today and tomorrow always, in detail: a small caps label, all-day appointments as
// yellow chips in one row, then time | title | pin + place | weather at that hour. Tomorrow
// one line per appointment when it does not fit otherwise. Later days only when the whole day
// fits, one line per appointment with the date on the left - nothing is cut, no "+ N more".
// Fine dotted lines separate the days.
void drawAgendaTile(Canvas& c, const Model& m, int xr) {
  tile(c, M, ROW3_Y, xr - M, ROW3_H, C_WHITE);
  const Weather& w = m.weather;
  const int64_t today = tu::localDay(m.now);
  const int X = M + 14, XR = xr - 14, Y1 = ROW3_Y + ROW3_H - 4;
  int TX = X + 70;  // title column; set below to the widest time shown + 10 px air
  const int rowH = 23, chipH = 17, sepH = 8, labH = 16, WXW = 44;  // WXW: weather column

  std::vector<std::pair<int64_t, std::vector<const CalEvent*>>> days;
  days.push_back({today, {}});  // today always first, even when empty
  for (auto& e : m.events) {
    if (!(e.end > m.now || (e.end == e.start && e.start >= m.now))) continue;  // over
    int64_t d = tu::localDay(e.start);
    if (d < today) d = today;  // ongoing multi-day appointments belong to today
    if (days.back().first != d) days.push_back({d, {}});
    days.back().second.push_back(&e);
  }

  auto pin = [&](int x, int base) {  // map pin, 7 px wide
    c.fillCircle(x + 3.5f, base - 7.5f, 3.5f, C_BLACK);
    float t[] = {x + 0.6f, base - 6.5f, x + 6.4f, base - 6.5f, x + 3.5f, (float)base};
    c.fillPolygon(t, 3, C_BLACK);
    c.fillCircle(x + 3.5f, base - 7.5f, 1.3f, C_WHITE);
  };
  auto hourAt = [&](time_t t) -> const WeatherHour* {
    if (!w.ok) return nullptr;
    for (auto& h : w.hours)
      if (t >= h.t && t < h.t + 3600) return &h;
    return nullptr;
  };
  // title, place and the weather at the hour the appointment starts (now, if running). The
  // weather shows whenever title and place still fit beside it, otherwise only if it rains or
  // snows - then the place is shortened first, the title last.
  auto titlePlace = [&](const CalEvent& e, int x, int base) {
    const WeatherHour* h = hourAt(e.start > m.now ? e.start : m.now);
    int full = text::width(F_TEXT, e.title) + (e.location.empty() ? 0 : 18 + text::width(F_SMALL, e.location));
    bool wet = h && (h->code >= 51 || (!isnan(h->precip) && h->precip >= 0.1f));
    bool wx = h && !isnan(h->temp) && (x + full <= XR - WXW || wet);
    int xr2 = XR;
    if (wx) {
      int tw = text::drawRight(c, F_SMALL_B, XR, base, deg(h->temp), C_BLACK);
      icon(c, h->code, h->isDay, XR - tw - 13, base - 6, 20);
      xr2 = XR - WXW;
    }
    int avail = xr2 - x;
    int minLoc = e.location.empty() ? 0 : std::min(text::width(F_SMALL, e.location), 36) + 18;
    int tw = text::draw(c, F_TEXT, x, base + 1, text::ellipsize(F_TEXT, e.title, avail - minLoc), C_BLACK);
    if (!e.location.empty()) {
      int lx = x + tw + 8;
      if (xr2 - lx - 10 > 12) {
        pin(lx, base);
        text::draw(c, F_SMALL, lx + 10, base, text::ellipsize(F_SMALL, e.location, xr2 - lx - 10), C_BLACK);
      }
    }
  };
  auto compactLabel = [&](int64_t day) {  // "MORGEN" or "SO 29."
    int yy, mo, dd;
    tu::civilFromDays(day, yy, mo, dd);
    return day == today + 1 ? std::string("MORGEN")
                            : upper(tu::WEEKDAY_SHORT[tu::weekdayMon0(day)]) + " " + std::to_string(dd) + ".";
  };
  auto chipText = [&](const CalEvent& e, int64_t day) {
    std::string t = e.title;
    int64_t endDay = tu::localDay(e.end - 1);
    if (endDay > day) t += "  bis " + std::string(tu::WEEKDAY_SHORT[tu::weekdayMon0(endDay)]);
    return t;
  };
  auto chip = [&](const std::string& t, int x, int y, int maxW) {
    int cw = std::min(maxW, text::width(F_SMALL, t) + 12);
    c.fillRoundRect(x, y + 3, cw, chipH, 5, C_YELLOW);
    c.roundRect(x, y + 3, cw, chipH, 5, C_BLACK);
    text::draw(c, F_SMALL, x + 6, y + 16, text::ellipsize(F_SMALL, t, cw - 10), C_BLACK);
  };
  // lays out one day from y (draw = false only measures); returns the height used
  auto layDay = [&](int64_t day, const std::vector<const CalEvent*>& list, bool detailed, int y, bool draw) {
    int y0 = y;
    if (detailed) {
      if (draw) {
        std::string lab = day == today ? "HEUTE" : "MORGEN  " + upper(shortDate(day));
        text::draw(c, F_SMALL_B, X, y + 12, lab, day == today ? C_RED : C_BLACK);
      }
      y += labH;
      if (list.empty()) {
        if (draw) text::draw(c, F_TEXT, X, y + 18, day == today ? "Keine Termine mehr" : "Keine Termine", C_BLACK);
        return y + rowH - y0;
      }
      int cx = X;
      bool chips = false;
      for (auto* e : list) {  // all-day: chips side by side, wrapping
        if (!e->allDay) continue;
        std::string t = chipText(*e, day);
        int need = std::min(XR - X, text::width(F_SMALL, t) + 12);
        if (cx > X && cx + need > XR) { cx = X; y += chipH + 4; }
        if (draw && y + chipH + 3 <= Y1) chip(t, cx, y, XR - cx);
        cx += need + 6;
        chips = true;
      }
      if (chips) y += chipH + 6;
      for (auto* e : list) {  // timed: time | title | place | weather
        if (e->allDay) continue;
        if (draw && y + rowH <= Y1) {
          int base = y + 17;
          if (e->start <= m.now) {  // running: red dot and "-13:00" (until 13:00)
            c.fillCircle(X + 3, base - 5, 3, C_RED);
            c.fillRect(X + 9, base - 5, 7, 2, C_RED);
            text::draw(c, F_SMALL_B, X + 19, base, tu::hhmm(e->end), C_RED);
          } else {
            text::draw(c, F_SMALL_B, X, base, tu::hhmm(e->start), C_BLACK);
          }
          titlePlace(*e, TX, base);
        }
        y += rowH;
      }
    } else {  // one line per appointment, the date on the first one
      bool first = true;
      for (auto* e : list) {
        if (draw && y + rowH <= Y1) {
          int base = y + 17;
          if (first) text::draw(c, F_SMALL_B, X, base, compactLabel(day), C_BLACK);
          if (e->allDay) chip(chipText(*e, day), TX, y, XR - TX);
          else titlePlace(*e, TX + text::draw(c, F_SMALL_B, TX, base, tu::hhmm(e->start), C_BLACK) + 8, base);
        }
        first = false;
        y += rowH;
      }
    }
    return y - y0;
  };

  int y = ROW3_Y + 6;
  if (!m.calOk) {
    text::draw(c, F_SMALL_B, X, y + 12, "HEUTE", C_RED);
    text::draw(c, F_TEXT, X, y + 36, "Kalender nicht erreichbar", C_RED);
    return;
  }
  // 1) which days appear, and how (the heights do not depend on the title column)
  struct Plan { size_t g; bool detailed; };
  std::vector<Plan> plan;
  for (size_t g = 0, yy = y; g < days.size(); g++) {
    int64_t day = days[g].first;
    const auto& list = days[g].second;
    int sep = g ? sepH : 0;
    bool fitsDetailed = (int)yy + sep + layDay(day, list, true, 0, false) <= Y1;
    bool fitsCompact = (int)yy + sep + layDay(day, list, false, 0, false) <= Y1;
    bool detailed;
    if (day == today) detailed = true;                   // always, even if it has to be cut
    else if (day == today + 1) {                         // always; compact when tight
      detailed = fitsDetailed;
      if (!fitsDetailed && !fitsCompact && (int)yy + sep + rowH > Y1) break;
    } else if (fitsCompact) detailed = false;            // later days: only whole days
    else break;
    plan.push_back({g, detailed});
    yy += sep + layDay(day, list, detailed, 0, false);
    if ((int)yy >= Y1) break;
  }
  // 2) the title column starts right after the widest time (or date) shown, with 10 px air
  int colW = 30;
  for (auto& p : plan) {
    int64_t day = days[p.g].first;
    for (auto* e : days[p.g].second) {
      if (!p.detailed) colW = std::max(colW, text::width(F_SMALL_B, compactLabel(day)));
      else if (!e->allDay)
        colW = std::max(colW, (e->start <= m.now ? 19 : 0) + text::width(F_SMALL_B, tu::hhmm(e->start <= m.now ? e->end : e->start)));
    }
  }
  TX = X + colW + 10;
  // 3) draw
  for (size_t k = 0; k < plan.size(); k++) {
    if (k) { y += 4; c.dottedHline(X, y, XR - X, C_BLACK, 1, 1); y += 4; }
    y += layDay(days[plan[k].g].first, days[plan[k].g].second, plan[k].detailed, y, true);
  }
}

// SRF story: photo with rounded top corners, kicker, title, lead. The largest type in which title
// and lead fit completely; for that the photo gets flatter first (140 -> 100 px), only then the
// type smaller. Only if even the smallest type does not fit is the lead cut with "...".
struct TextStyle { const uint8_t *title, *lead; int lhT, lhB, gap; };
int storyNeed(const NewsItem& n, int w, const TextStyle& st) {  // -1: title over 4 lines
  auto tl = text::wrap(st.title, n.title, w, 99), ll = text::wrap(st.lead, n.lead, w, 99);
  if (tl.size() > 4) return -1;
  return (n.kicker.empty() ? 0 : 18) + (int)tl.size() * st.lhT + st.gap + (int)ll.size() * st.lhB;
}

void drawNewsTile(Canvas& c, const Model& m) {
  tile(c, NEWS_X, M, NEWS_W, NEWS_H, C_WHITE);
  const int X = NEWS_X + 12, TW = NEWS_W - 24, BOTTOM = M + NEWS_H - 8;
  if (!m.newsOk) {
    text::draw(c, F_TEXT, X, M + 30, "News nicht erreichbar", C_RED);
    return;
  }
  const NewsItem& n = m.news;
  static const TextStyle ST[] = {{F_HEAD, F_TEXT, 23, 20, 6}, {F_TEXT_B, F_TEXT, 19, 20, 6},
                                 {F_TEXT_B, F_BODY, 19, 16, 4}};
  const int PH_MAX = 140, PH_MIN = 100;
  const bool photo = m.photo.rgb != nullptr;
  int s = 2, ph = photo ? PH_MIN : 0;
  for (int k = 0; k < 3; k++) {
    int need = storyNeed(n, TW, ST[k]);
    if (need < 0) continue;
    int room = BOTTOM - M - 8 - need;  // what is left for the photo above the text
    if (!photo && room >= 26) { s = k; break; }
    if (photo && room >= PH_MIN) { s = k; ph = std::min(PH_MAX, room); break; }
  }
  int y = M + 8;
  if (photo) {
    dither::photo(c, NEWS_X, M, NEWS_W, ph, m.photo.rgb, m.photo.w, m.photo.h);
    roundTopCorners(c, NEWS_X, M, NEWS_W, R_TILE, C_BLACK);
    int bw = text::width(F_TINY_B, "SRF NEWS") + 10;
    c.fillRoundRect(NEWS_X + 8, M + ph - 24, bw, 16, 4, C_RED);
    text::draw(c, F_TINY_B, NEWS_X + 13, M + ph - 12, "SRF NEWS", C_WHITE);
    y = M + ph + 8;
  } else {
    int bw = text::width(F_TINY_B, "SRF NEWS") + 10;
    c.fillRoundRect(X, y, bw, 16, 4, C_RED);
    text::draw(c, F_TINY_B, X + 5, y + 12, "SRF NEWS", C_WHITE);
    y += 22;
  }
  const TextStyle& st = ST[s];
  if (!n.kicker.empty()) {
    text::draw(c, F_SMALL_B, X, y + 12, text::ellipsize(F_SMALL_B, upper(n.kicker), TW), C_RED);
    y += 18;
  }
  for (auto& l : text::wrap(st.title, n.title, TW, 4)) {
    y += st.lhT;
    text::draw(c, st.title, X, y + text::descent(st.title) - 1, l, C_BLACK);
  }
  y += st.gap;
  int maxLead = (BOTTOM - y) / st.lhB;
  if (maxLead <= 0) return;
  for (auto& l : text::wrap(st.lead, n.lead, TW, maxLead)) {
    y += st.lhB;
    text::draw(c, st.lead, X, y + text::descent(st.lead) - 1, l, C_BLACK);
  }
}

// NASA's picture of the day instead of the SRF story (left button): the whole picture on black, as
// large as the tile allows, then date and credit, title and as much of the explanation as fits
void drawApodTile(Canvas& c, const Model& m) {
  static_assert(APOD_W == NEWS_W, "the picture spans the tile");
  tile(c, NEWS_X, M, NEWS_W, NEWS_H, C_WHITE);
  const int X = NEWS_X + 12, TW = NEWS_W - 24, BOTTOM = M + NEWS_H - 8;
  const int bw = text::width(F_TINY_B, "NASA") + 10;
  auto badge = [&](int bx, int by) {
    c.fillRoundRect(bx, by, bw, 16, 4, C_BLUE);
    text::draw(c, F_TINY_B, bx + 5, by + 12, "NASA", C_WHITE);
  };
  const std::string credit = m.apodOk && !m.apod.credit.empty() ? "Bild: " + m.apod.credit : "";
  bool creditShown = false;
  int y = M + 8;
  if (m.apodOk && m.photo.rgb && m.photo.w > 0 && m.photo.h > 0) {
    c.fillRect(NEWS_X, M, NEWS_W, APOD_H, C_BLACK);  // space around the picture
    int w = APOD_W, h = APOD_H;
    if ((float)m.photo.w / m.photo.h > (float)w / h) h = std::max(1, (int)lroundf((float)w * m.photo.h / m.photo.w));
    else w = std::max(1, (int)lroundf((float)h * m.photo.w / m.photo.h));
    dither::photo(c, NEWS_X + (APOD_W - w) / 2, M + (APOD_H - h) / 2, w, h, m.photo.rgb, m.photo.w, m.photo.h);
    roundTopCorners(c, NEWS_X, M, NEWS_W, R_TILE, C_BLACK);
    badge(NEWS_X + 8, M + APOD_H - 24);
    if (!credit.empty()) {  // the credit on the picture, right of the badge
      std::string t = text::ellipsize(F_TINY, credit, APOD_W - bw - 36);
      int cw = text::width(F_TINY, t) + 10, cx = NEWS_X + NEWS_W - 8 - cw;
      c.fillRoundRect(cx, M + APOD_H - 24, cw, 16, 4, C_BLACK);
      text::draw(c, F_TINY, cx + 5, M + APOD_H - 12, t, C_WHITE);
      creditShown = true;
    }
    y = M + APOD_H + 8;
  } else {
    badge(X, y);
    y += 22;
  }
  if (!m.apodOk) {
    text::draw(c, F_TEXT, X, y + 20, "NASA-Bild nicht erreichbar", C_RED);
    return;
  }
  const Apod& a = m.apod;
  std::string kicker;
  if (a.published) {
    struct tm lt;
    localtime_r(&a.published, &lt);
    kicker = std::to_string(lt.tm_mday) + ". " + tu::MONTH[lt.tm_mon] + " " + std::to_string(lt.tm_year + 1900);
  }
  if (!kicker.empty()) {
    text::draw(c, F_SMALL_B, X, y + 12, text::ellipsize(F_SMALL_B, upper(kicker), TW), C_BLUE);
    y += 18;
  }
  if (!creditShown && !credit.empty()) {  // no picture to put it on: a line of its own
    text::draw(c, F_TINY, X, y + 10, text::ellipsize(F_TINY, credit, TW), C_BLACK);
    y += 14;
  }
  // the title as large as it fits in two lines, else smaller in up to three
  const uint8_t* tf = text::wrap(F_HEAD, a.title, TW, 99).size() <= 2 ? F_HEAD : F_TEXT_B;
  const int lhT = tf == F_HEAD ? 23 : 19;
  for (auto& l : text::wrap(tf, a.title, TW, tf == F_HEAD ? 2 : 3)) {
    y += lhT;
    text::draw(c, tf, X, y + text::descent(tf) - 1, l, C_BLACK);
  }
  y += 4;
  int maxLines = (BOTTOM - y) / 16;
  if (maxLines <= 0) return;
  for (auto& l : text::wrap(F_BODY, a.explanation, TW, maxLines)) {
    y += 16;
    text::draw(c, F_BODY, X, y + text::descent(F_BODY) - 1, l, C_BLACK);
  }
}

// fuel: green when the trip to the station pays off against the Swiss average, red when not
void drawFuelTile(Canvas& c, const Model& m) {
  const int y0 = M + NEWS_H + G, h = ROW3_Y + ROW3_H - y0, X = NEWS_X + 12;
  float be = fuel::breakEvenLitres(m.fuelPrice, m.fuelAvg, m.fuelDetourKm, m.fuelL100km);
  bool worth = !isnan(be) && be <= m.fuelFillLitres;
  uint8_t fill = isnan(be) ? C_WHITE : worth ? C_GREEN : C_RED, ink = fill == C_WHITE ? C_BLACK : C_WHITE;
  tile(c, NEWS_X, y0, NEWS_W, h, fill);
  text::draw(c, F_TINY_B, X, y0 + 16, "BENZIN BLEIFREI 95, FR./L", ink);
  if (isnan(m.fuelPrice) && isnan(m.fuelAvg)) {
    text::draw(c, F_BODY, X, y0 + 40, "Preise nicht erreichbar", ink);
    return;
  }
  std::string prices;
  if (!isnan(m.fuelPrice)) prices += m.fuelStation + " " + chf(m.fuelPrice);
  if (!isnan(m.fuelAvg)) prices += (prices.empty() ? "\xC3\x98 Schweiz " : "   \xC3\x98 Schweiz ") + chf(m.fuelAvg);
  text::draw(c, F_SMALL_B, X, y0 + 34, prices, ink);
  if (!isnan(be)) {
    std::string v = isinf(be) ? "Hinfahren lohnt nicht"
                    : worth   ? "Hinfahren lohnt ab " + fmt("%.0f", ceilf(be)) + " l"
                              : "lohnt erst ab " + fmt("%.0f", ceilf(be)) + " l";
    if (worth) tick(c, X, y0 + 60, ink);
    else cross(c, X, y0 + 60, ink);
    text::draw(c, F_TEXT_B, X + 18, y0 + 62, v, ink);
  }
}

// Heads for "who is home" as pixel art, 19 px high: # hair, eyes, mouth, . skin, o white rim (keeps the black
// hair visible on green and on black). Drawn for this size; scaled down, emoji blur in six colours.
const char* const HEAD_SHORT[] = {
    "       oooooo      ",
    "     oo######oo    ",
    "    o##########o   ",
    "   o############o  ",
    "  o##############o ",
    " o###############o ",
    " o#########...###o ",
    " o######.......##o ",
    " o#.............#o ",
    "o.....##...##.....o",
    "o.....##...##.....o",
    "o.....##...##.....o",
    " o...............o ",
    " o....#.....#....o ",
    "  o....#####....o  ",
    "   o...........o   ",
    "    o.........o    ",
    "     oo.....oo     ",
    "       ooooo       ",
    nullptr};
const char* const HEAD_LONG[] = {
    "       ooooooo       ",
    "     oo#######oo     ",
    "    o###########o    ",
    "   o#############o   ",
    "  o###############o  ",
    " o#########..######o ",
    " o#######......####o ",
    " o###...........###o ",
    " o##...##...##...##o ",
    " o##...##...##...##o ",
    " o##...##...##...##o ",
    " o##.............##o ",
    "o###...#.....#...###o",
    "o####...#####...####o",
    "o#####.........#####o",
    "o######.......######o",
    "o######ooooooo######o",
    " o####o       o####o ",
    "  oooo         oooo  ",
    nullptr};

// in colour (home) or black and white (away, unknown); (x, y) = bottom left of a box 21 px wide, times `k`
void drawHead(Canvas& c, int x, int y, bool longHair, bool colour, int k = 1) {
  const char* const* rows = longHair ? HEAD_LONG : HEAD_SHORT;
  int h = 0;
  while (rows[h]) h++;
  x += (21 - (int)strlen(rows[0])) / 2 * k;
  for (int j = 0; j < h; j++)
    for (int i = 0; rows[j][i]; i++) {
      const char p = rows[j][i];
      if (p != ' ')
        c.fillRect(x + i * k, y + 1 - (h - j) * k, k, k, p == '#' ? C_BLACK : p == '.' && colour ? C_YELLOW : C_WHITE);
    }
}

// Who is home, between x = a and b of the status line: a green tile and a head in colour = home, only
// an outline and no colour = away, the same with "?" = unknown. Little room: smaller type, then no heads.
void drawPeople(Canvas& c, const std::vector<Person>& people, int a, int b) {
  static const struct { const uint8_t *home, *away; int head, pad; } LOOK[] = {
      {F_TEXT_B, F_TEXT, 27, 8}, {F_SMALL_B, F_SMALL, 25, 5}, {F_SMALL_B, F_SMALL, 0, 6}};
  const int n = (int)people.size();
  auto label = [](const Person& p) { return p.state == '?' ? p.name + " ?" : p.name; };
  for (auto& l : LOOK) {
    int w = 0;  // all tiles as wide as the widest, whoever is home
    for (auto& p : people) w = std::max(w, std::max(text::width(l.home, p.name), text::width(l.away, label(p))));
    w += l.head + 2 * l.pad;
    const int all = n * w + (n - 1) * G;
    if (all > b - a) continue;  // shortcut: nothing at all if even the last look is too wide; 4 names of 6 letters fit
    int x = a + (b - a - all) / 2;
    for (auto& p : people) {
      const bool home = p.state == 'h';
      const uint8_t* f = home ? l.home : l.away;
      if (home) c.fillRoundRect(x, STATUS_Y - 17, w, 23, 7, C_GREEN);
      else c.roundRect(x, STATUS_Y - 17, w, 23, 7, C_WHITE);
      // centred as if home, so that the head does not jump when someone leaves
      int tx = x + (w - l.head - (p.state == '?' ? text::width(f, label(p)) : text::width(l.home, p.name))) / 2;
      if (l.head) drawHead(c, tx, STATUS_Y + 3, p.figure == 'w', home);
      text::draw(c, f, tx + l.head, STATUS_Y, label(p), C_WHITE);
      x += w + G;
    }
    return;
  }
}

// Status line on black: indoor climate left; hints, battery and time of the update right; who is
// home in the middle.
void drawStatusLine(Canvas& c, const Model& m) {
  const int y = STATUS_Y;
  int left = M + 4;
  if (!isnan(m.indoorTemp)) {
    std::string s = "Innen " + fmt("%.1f", m.indoorTemp) + "\xC2\xB0";
    if (!isnan(m.indoorHum)) s += "  " + fmt("%.0f%%", m.indoorHum);
    left += text::draw(c, F_SMALL, left, y, s, C_WHITE);
  }
  int x = 800 - M - 4 - text::drawRight(c, F_SMALL, 800 - M - 4, y, "Stand " + tu::hhmm(m.now), C_WHITE);
  auto pill = [&](const std::string& t, uint8_t col) {  // coloured pill for what needs attention
    int w = text::width(F_SMALL_B, t) + 12;
    x -= 14 + w;
    c.fillRoundRect(x, y - 13, w, 17, 5, col);
    text::draw(c, F_SMALL_B, x + 6, y, t, C_WHITE);
  };
  if (m.batteryPct >= 0) {
    std::string b = "Akku " + std::to_string(m.batteryPct) + "%";
    if (m.batteryPct <= 15) pill(b, C_RED);
    else x -= 14 + text::drawRight(c, F_SMALL, x - 14, y, b, C_WHITE);
  }
  if (!m.status.empty()) pill(m.status, C_RED);
  if (m.air.kind != AirAdvice::NONE && !m.airOverlay) pill("L\xC3\xBC" "ften", m.air.urgent ? C_RED : C_BLUE);
  if (!m.people.empty()) drawPeople(c, m.people, left + 24, x - 24);
}

// open window with air flowing in, drawn in `ink`, about 150 x 150 px from (x, y)
void windowGlyph(Canvas& c, int x, int y, uint8_t ink) {
  c.roundRect(x, y, 96, 140, 6, ink, 6);                                  // frame
  float sash[] = {x + 8.f, y + 8.f, x + 58.f, y + 30.f, x + 58.f, y + 110.f, x + 8.f, y + 132.f};
  for (int i = 0; i < 4; i++)
    c.thickLine(sash[2 * i], sash[2 * i + 1], sash[2 * ((i + 1) % 4)], sash[2 * ((i + 1) % 4) + 1], 5, ink);
  c.thickLine(x + 50, y + 70, x + 40, y + 74, 4, ink);                     // handle
  for (int k = 0; k < 3; k++) {                                            // air flowing in
    float yy = y + 42 + 30 * k, x0 = x + 150, x1 = x + 106;
    c.thickLine(x0, yy, x1 + 6, yy, 5, ink);
    float head[] = {x1 + 14.f, yy - 9, x1 + 14.f, yy + 9, (float)x1, yy};
    c.fillPolygon(head, 3, ink);
  }
}

// The ventilation coach, big over the dashboard (the status line stays): blue for moisture, red
// when urgent, green for cooling. Below the headline the "why": bars on the left (water in the
// air inside and outside, the cold wall corner against the mould limit; or the temperatures),
// a graph on the right (room humidity of the last 12 hours; or the next 12 hours outside against
// the room, with the time window for airing). The right button hides it.
void drawAirOverlay(Canvas& c, const Model& m) {
  const AirAdvice& a = m.air;
  const bool dry = a.kind == AirAdvice::DRY;
  const uint8_t bg = dry ? (a.urgent ? C_RED : C_BLUE) : C_GREEN, ink = C_WHITE;
  const int X0 = M, Y0 = M, X1 = 800 - M, Y1 = 452, PAD = 32;
  c.fillRect(0, 0, 800, Y1 + 4, C_BLACK);  // no tile corner may show behind the rounded card
  c.fillRoundRect(X0, Y0, X1 - X0, Y1 - Y0, 16, bg);

  // headline
  windowGlyph(c, X0 + PAD, Y0 + 22, ink);
  const int TX = X0 + PAD + 190;
  text::draw(c, F_BIG, TX, Y0 + 84, "Jetzt l\xC3\xBC" "ften", ink);
  std::string how = dry ? std::to_string(a.minutes) + " Minuten Fenster weit auf, nicht kippen"
                        : "Draussen ist es k\xC3\xBC" "hler: am besten quer l\xC3\xBC" "ften";
  text::draw(c, F_HEAD, TX, Y0 + 120, how, ink);
  std::string why = !dry ? (a.urgent ? "Es ist heiss in der Wohnung" : "Die Wohnung ist warm")
                  : a.rhWall >= 100 ? "Kondenswasser in kalten Ecken"
                  : a.rhWall >= 80  ? "Schimmelgefahr in kalten Ecken"
                                    : "Die Raumluft ist zu feucht";
  text::draw(c, F_TEXT, TX, Y0 + 148, why + (a.rain ? ", trotz Regen kurz l\xC3\xBC" "ften" : ""), ink);
  text::drawRight(c, F_SMALL_B, X1 - PAD, Y0 + 26, "Gr\xC3\xBCne Taste: ausblenden", ink);

  // a fine line between "what to do" (above) and "why" (below)
  for (int x = X0 + PAD; x < X1 - PAD; x += 4) c.hline(x, Y0 + 172, 2, ink);

  // the "why" in two blocks with the same top and bottom: bars on the left, a graph on the right
  const int TOP = Y0 + 188, BOT = Y1 - 22;                 // panel titles / lowest line
  const int LX = X0 + PAD, LX1 = LX + 330;                 // left block
  const int GX0 = LX1 + 40, GX1 = X1 - PAD;                // right block
  text::draw(c, F_SMALL_B, LX, TOP + 10, dry ? "WARUM L\xC3\x9C" "FTEN HILFT" : "WARUM JETZT", ink);

  // a bar row: label and value on one line, the bar below, the explanation under it
  int y = TOP + 22;
  const int ROW = 68, BH = 22;
  auto bar = [&](const char* label, float v, float vmax, const std::string& value, const std::string& note,
                 int limitPct = -1) {
    text::draw(c, F_TEXT_B, LX, y + 15, label, ink);
    text::drawRight(c, F_TEXT_B, LX1, y + 15, value, ink);
    int by = y + 22, bw = LX1 - LX;
    c.roundRect(LX, by, bw, BH, 7, ink, 2);
    int fw = std::max(14, std::min(bw, (int)lroundf(v / vmax * bw)));
    bool over = limitPct >= 0 && v >= limitPct;
    c.fillRoundRect(LX, by, fw, BH, 7, over && bg != C_RED ? C_RED : ink);
    if (limitPct >= 0) c.fillRect(LX + bw * limitPct / 100 - 1, by - 5, 3, BH + 10, over && bg != C_RED ? ink : C_BLACK);
    text::draw(c, F_SMALL, LX, by + BH + 14, note, ink);
    y += ROW;
  };
  if (dry) {
    float vmax = std::max(a.ahIn, a.ahOut) * 1.05f;
    bar("Innen", a.ahIn, vmax, fmt("%.1f g", a.ahIn),
        "Wasser je m\xC2\xB3 Luft, " + fmt("%.0f%%", a.rhIn) + " bei " + fmt("%.0f", a.tIn) + "\xC2\xB0");
    bar("Draussen", a.ahOut, vmax, fmt("%.1f g", a.ahOut),
        fmt("%.0f%%", a.rhOut) + " bei " + fmt("%.0f", a.tOut) + "\xC2\xB0: weniger Wasser als drinnen");
    // over 100 % means the corner is below the dew point: water condenses there
    bool wet = a.rhWall >= 100;
    bar("Kalte Wandecke", std::min(100.0f, a.rhWall), 100, wet ? "100%" : fmt("%.0f%%", a.rhWall),
        "ca. " + fmt("%.0f", a.tWall) + "\xC2\xB0 warm  |  " + (wet ? "unter dem Taupunkt: nass" : "Schimmel ab 80%"), 80);
  } else {
    float vmax = std::max(a.tIn, a.tOut) * 1.05f;
    bar("Innen", a.tIn, vmax, fmt("%.1f", a.tIn) + "\xC2\xB0", fmt("%.0f%% Luftfeuchte", a.rhIn));
    bar("Draussen", a.tOut, vmax, fmt("%.1f", a.tOut) + "\xC2\xB0", fmt("%.0f%% Luftfeuchte", a.rhOut));
    text::draw(c, F_TEXT_B, LX, y + 15, "Unterschied", ink);
    text::drawRight(c, F_TEXT_B, LX1, y + 15, fmt("%.1f", a.tIn - a.tOut) + "\xC2\xB0 k\xC3\xBC" "hler", ink);
    text::draw(c, F_SMALL, LX, y + 37, "draussen als drinnen", ink);
  }

  // right: a graph over the same height
  const int GY0 = TOP + 34, GY1 = BOT - 18;
  auto axis = [&](const char* title) {
    text::draw(c, F_SMALL_B, GX0, TOP + 10, title, ink);
    c.hline(GX0, GY1, GX1 - GX0, ink);
  };
  if (dry) {
    axis("RAUMFEUCHTE, LETZTE 12 STUNDEN");
    const float lo = 30, hi = 90;
    auto gy = [&](float v) { return GY1 - (std::max(lo, std::min(hi, v)) - lo) / (hi - lo) * (GY1 - GY0); };
    const time_t t0 = m.now - 12 * 3600;
    auto gx = [&](time_t t) { return GX0 + (float)(t - t0) / (12 * 3600) * (GX1 - GX0); };
    for (int x = GX0; x < GX1; x += 6) c.hline(x, (int)gy(60), 3, ink);  // the 60 % line
    text::draw(c, F_SMALL, GX0, (int)gy(60) - 5, "60%: ab hier zu feucht", ink);
    for (int v : {40, 80}) text::draw(c, F_TINY, GX0, (int)gy(v) + 4, std::to_string(v) + "%", ink);
    std::vector<std::pair<float, float>> pts;
    for (auto& p : m.rhHistory)
      if (p.first >= t0 && p.first <= m.now && !isnan(p.second)) pts.push_back({gx(p.first), gy(p.second)});
    if (!isnan(a.rhIn)) pts.push_back({(float)GX1, gy(a.rhIn)});
    if (pts.size() >= 2) {
      for (size_t i = 1; i < pts.size(); i++) c.thickLine(pts[i - 1].first, pts[i - 1].second, pts[i].first, pts[i].second, 3.5f, ink);
      for (auto& p : pts) c.fillCircle(p.first, p.second, 3, ink);
    } else {
      text::draw(c, F_SMALL, GX0 + 36, (int)gy(50) + 5, "Der Verlauf wird aufgezeichnet.", ink);
    }
    if (!isnan(a.rhIn)) text::drawRight(c, F_HEAD, GX1, (int)gy(a.rhIn) - 10, fmt("%.0f%%", a.rhIn), ink);
    text::draw(c, F_SMALL, GX0, BOT, "vor 12 h", ink);
    text::drawCenter(c, F_SMALL, (GX0 + GX1) / 2, BOT, "vor 6 h", ink);
    text::drawRight(c, F_SMALL, GX1, BOT, "jetzt", ink);
  } else {
    axis("DIE N\xC3\x84" "CHSTEN 12 STUNDEN");
    const Weather& w = m.weather;
    std::vector<const WeatherHour*> hs;
    for (auto& h : w.hours)
      if (h.t + 3600 > m.now && h.t <= m.now + 12 * 3600 && !isnan(h.temp)) hs.push_back(&h);
    if (hs.size() >= 2) {
      float lo = a.tIn, hi = a.tIn;
      for (auto* h : hs) { lo = std::min(lo, h->temp); hi = std::max(hi, h->temp); }
      lo -= 1; hi += 1;
      const int PY1 = GY1 - 12;  // the airing window runs as a bar between the curve and the axis
      auto gy = [&](float v) { return PY1 - (v - lo) / (hi - lo) * (PY1 - GY0); };
      float step = (float)(GX1 - GX0) / (hs.size() - 1);
      for (size_t i = 0; i < hs.size(); i++) {
        if (hs[i]->temp > a.tIn - 1) continue;
        int xa = std::max(GX0, (int)(GX0 + step * (i - 0.5f))), xb = std::min(GX1, (int)(GX0 + step * (i + 0.5f)) + 1);
        c.fillRect(xa, GY1 - 8, xb - xa, 8, ink);
      }
      for (int x = GX0; x < GX1; x += 6) c.hline(x, (int)gy(a.tIn), 3, ink);  // inside
      text::drawRight(c, F_SMALL, GX1, (int)gy(a.tIn) - 5, "innen " + fmt("%.0f", a.tIn) + "\xC2\xB0", ink);
      for (size_t i = 1; i < hs.size(); i++)
        c.thickLine(GX0 + step * (i - 1), gy(hs[i - 1]->temp), GX0 + step * i, gy(hs[i]->temp), 3.5f, ink);
      for (size_t i = 0; i < hs.size(); i += 3)
        text::drawCenter(c, F_SMALL, (int)(GX0 + step * i), BOT, tu::hhmm(hs[i]->t).substr(0, 2) + " h", ink);
      text::draw(c, F_SMALL, GX0, GY0 - 6, "Balken unten: L\xC3\xBC" "ftfenster (draussen k\xC3\xBC" "hler)", ink);
    } else {
      text::draw(c, F_SMALL, GX0, GY0 + 30, "Keine Stundenprognose erreichbar.", ink);
    }
  }
}

// Everyone is home: bunting, confetti and big heads with crowns on the whole panel. With the guest: bonus
// level, rays and the guest in the middle as a clown.
void drawParty(Canvas& c, const Model& m) {
  static const uint8_t COL[] = {C_RED, C_YELLOW, C_GREEN, C_WHITE, C_BLUE};
  static const uint8_t GEM[][2] = {{C_RED, C_NONE}, {C_GREEN, C_NONE}, {C_BLUE, C_NONE}, {C_RED, C_BLUE}};  // jewels, the last ones purple
  const bool bonus = m.guest.state == 'h' && !m.guest.name.empty();
  const int n = (int)m.people.size() + bonus, mid = n / 2, W = 800 / n, K = std::min(7, W / 26);
  const std::string title = bonus ? "BONUSLEVEL!" : "PARTY!";
  const int tw = text::width(F_BIG, title), TX = 400 - tw / 2;
  c.fill(C_BLACK);
  if (bonus) {
    const float X = W * mid + W / 2.f, Y = 330, PI2 = 6.2831853f;
    for (int i = 0; i < 14; i++) {
      const float a = PI2 * i / 14, b = a + PI2 / 28;
      const float ray[] = {X, Y, X + 700 * cosf(a), Y + 700 * sinf(a), X + 700 * cosf(b), Y + 700 * sinf(b)};
      c.fillPolygon(ray, 3, C_BLUE);
    }
    for (int y = 0; y < 480; y++)  // darker, so that blue hats and flags stand out
      for (int x = y & 1; x < 800; x += 2) c.pixel(x, y, C_BLACK);
    c.fillRoundRect(TX - 20, 66, tw + 40, 118, 14, C_BLACK);
    c.roundRect(TX - 20, 66, tw + 40, 118, 14, C_WHITE, 3);
  }
  uint32_t seed = 7;
  auto rnd = [&](int k) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % k); };
  for (int i = 0; i < 450; i++) {  // confetti, not behind the headline and the faces
    const int x = rnd(800), y = 60 + rnd(420), a = rnd(9) - 4, b = rnd(9) - 4;
    const uint8_t col = COL[rnd(5)];
    if ((abs(x - 400) < tw / 2 + 24 && y < 190) || (y > 431 - 19 * K && abs(x % W - W / 2) < 12 * K)) continue;
    if (i % 3) c.thickLine(x, y, x + a, y + b, 5, col);
    else c.fillCircle(x, y, 3.5f, col);
  }
  for (int i = 0; i < 20; i++) {  // bunting, hanging in four arcs
    auto sag = [](float x) { float t = fmodf(x, 200) / 100 - 1; return 6 + 22 * (1 - t * t); };
    const float x = i * 40.f, y0 = sag(x + 4), y1 = sag(x + 36);
    c.thickLine(x, sag(x), x + 39.9f, sag(x + 39.9f), 2, C_WHITE);
    const float flag[] = {x + 4, y0, x + 36, y1, x + 20, (y0 + y1) / 2 + 30};
    c.fillPolygon(flag, 3, COL[i % 5]);
  }
  int x = TX;
  for (size_t i = 0; i < title.size(); i++) x += text::draw(c, F_BIG, x, 138, title.substr(i, 1), COL[i % 4]);
  text::drawCenter(c, F_HEAD, 400, 172, bonus ? m.guest.name + " ist auch da" : "Alle sind zuhause", C_WHITE);
  for (int i = 0; i < n; i++) {
    const bool guest = bonus && i == mid;
    const int k = bonus && i > mid ? i - 1 : i;  // everyone keeps their crown in the bonus level
    const Person& p = guest ? m.guest : m.people[k];
    const int cx = W * i + W / 2, bottom = 438, top = bottom - 19 * K;
    drawHead(c, cx - 21 * K / 2, bottom, p.figure == 'w', true, K);
    const float hw = 5.5f * K, hy = top + 3.5f * K;
    const int nw = text::width(F_HEAD, p.name);
    c.fillRoundRect(cx - nw / 2 - 10, 445, nw + 20, 27, 8, guest ? C_RED : C_GREEN);
    text::drawCenter(c, F_HEAD, cx, 466, p.name, C_WHITE);
    if (guest) {  // clown: tufts of red hair, hat in two colours with pompoms and a ruff, red nose
      const float tip = hy - 13 * K;
      for (int s : {-1, 1}) {
        c.fillCircle(cx + s * 8.5f * K, top + 4.5f * K, 2.2f * K, C_RED);
        c.fillCircle(cx + s * 10.2f * K, top + 7 * K, 2.2f * K, C_RED);
        const float half[] = {(float)cx, tip, (float)cx, hy, cx + s * hw, hy};
        c.fillPolygon(half, 3, s < 0 ? C_BLUE : C_YELLOW);
      }
      for (int j = -3; j <= 3; j++) c.fillCircle(cx + j * hw / 3, hy, 1.5f * K, C_WHITE);
      for (float t : {0.27f, 0.6f}) c.fillCircle(cx, hy - 13 * K * t, 1.1f * K, C_RED);
      c.fillCircle(cx, tip, 1.8f * K, C_RED);
      c.fillCircle(cx, bottom - 6.8f * K, 1.4f * K, C_RED);
      continue;
    }
    const float crown[] = {cx - hw, hy, cx + hw, hy, cx + hw * 1.2f, hy - 8 * K, cx + hw / 2, hy - 4 * K,
                           (float)cx, hy - 10 * K, cx - hw / 2, hy - 4 * K, cx - hw * 1.2f, hy - 8 * K};
    const uint8_t* gem = GEM[k % 4];
    c.fillPolygon(crown, 7, C_YELLOW);
    for (int j = -1; j <= 1; j++) {
      c.fillCircle(cx + j * hw * 1.2f, hy - (j ? 8 : 10) * K, K, gem[0], gem[1]);
      c.fillCircle(cx + j * hw * 0.6f, hy - 1.8f * K, 0.8f * K, gem[0], gem[1]);
    }
  }
}

}  // namespace

void render(Canvas& c, const Model& m) {
  if (m.party && !m.people.empty()) return drawParty(c, m);
  c.fill(C_BLACK);
  drawDateTile(c, m);
  drawWeatherTile(c, m);
  drawChartTile(c, m);
  int fx = drawForecastTile(c, m);
  drawAgendaTile(c, m, fx - G);
  if (m.apodMode) drawApodTile(c, m);
  else drawNewsTile(c, m);
  drawFuelTile(c, m);
  drawStatusLine(c, m);
  if (m.airOverlay && m.air.kind != AirAdvice::NONE) drawAirOverlay(c, m);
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
