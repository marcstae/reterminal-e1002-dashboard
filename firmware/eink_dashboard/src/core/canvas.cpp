#include "canvas.h"
#include <math.h>
#include <string.h>

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

void Canvas::setClip(int x, int y, int w, int h) {
  cx0 = imax(0, x); cy0 = imax(0, y);
  cx1 = imin(W, x + w); cy1 = imin(H, y + h);
}

void Canvas::fill(uint8_t c) { memset(px, c, W * H); }

void Canvas::hline(int x, int y, int w, uint8_t c) {
  if (y < cy0 || y >= cy1 || c == C_NONE) return;
  int a = imax(x, cx0), b = imin(x + w, cx1);
  if (a < b) memset(px + y * W + a, c, b - a);
}

void Canvas::vline(int x, int y, int h, uint8_t c) {
  for (int i = 0; i < h; i++) pixel(x, y + i, c);
}

void Canvas::fillRect(int x, int y, int w, int h, uint8_t c) {
  for (int i = 0; i < h; i++) hline(x, y + i, w, c);
}

void Canvas::rect(int x, int y, int w, int h, uint8_t c, int t) {
  fillRect(x, y, w, t, c);
  fillRect(x, y + h - t, w, t, c);
  fillRect(x, y, t, h, c);
  fillRect(x + w - t, y, t, h, c);
}

void Canvas::fillRoundRect(int x, int y, int w, int h, int r, uint8_t c) {
  if (r * 2 > h) r = h / 2;
  if (r * 2 > w) r = w / 2;
  for (int j = 0; j < h; j++) {
    int inset = 0;
    float dy = 0;
    if (j < r) dy = r - j - 0.5f;
    else if (j >= h - r) dy = j - (h - r) + 0.5f;
    if (dy > 0) inset = (int)lroundf(r - sqrtf(fmaxf(0.f, r * r - dy * dy)));
    hline(x + inset, y + j, w - 2 * inset, c);
  }
}

void Canvas::roundRect(int x, int y, int w, int h, int r, uint8_t c, int t) {
  // draw by difference: outer minus inner, row by row
  for (int j = 0; j < h; j++) {
    auto insetAt = [&](int jj, int hh, int rr) -> int {
      float dy = 0;
      if (jj < rr) dy = rr - jj - 0.5f;
      else if (jj >= hh - rr) dy = jj - (hh - rr) + 0.5f;
      if (dy <= 0) return 0;
      return (int)lroundf(rr - sqrtf(fmaxf(0.f, rr * rr - dy * dy)));
    };
    int o = insetAt(j, h, r);
    int ji = j - t, hi = h - 2 * t, ri = imax(0, r - t);
    if (ji < 0 || ji >= hi) { hline(x + o, y + j, w - 2 * o, c); continue; }
    int in = insetAt(ji, hi, ri) + t;
    hline(x + o, y + j, in - o, c);
    hline(x + w - in, y + j, in - o, c);
  }
}

void Canvas::line(int x0, int y0, int x1, int y1, uint8_t c) {
  int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
  int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    pixel(x0, y0, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void Canvas::dottedHline(int x, int y, int w, uint8_t c, int on, int off) {
  for (int i = 0; i < w; i++)
    if (i % (on + off) < on) pixel(x + i, y, c);
}

void Canvas::thickLine(float x0, float y0, float x1, float y1, float width, uint8_t c) {
  float r = width * 0.5f;
  int bx0 = (int)floorf(fminf(x0, x1) - r), bx1 = (int)ceilf(fmaxf(x0, x1) + r);
  int by0 = (int)floorf(fminf(y0, y1) - r), by1 = (int)ceilf(fmaxf(y0, y1) + r);
  float vx = x1 - x0, vy = y1 - y0, len2 = vx * vx + vy * vy;
  for (int y = by0; y <= by1; y++)
    for (int x = bx0; x <= bx1; x++) {
      float px_ = x + 0.5f - x0, py_ = y + 0.5f - y0;
      float t = len2 > 0 ? (px_ * vx + py_ * vy) / len2 : 0;
      t = t < 0 ? 0 : (t > 1 ? 1 : t);
      float dx = px_ - t * vx, dy = py_ - t * vy;
      if (dx * dx + dy * dy <= r * r) pixel(x, y, c);
    }
}

void Canvas::fillCircle(float cx, float cy, float r, uint8_t c, uint8_t mix) {
  int y0 = (int)floorf(cy - r), y1 = (int)ceilf(cy + r);
  for (int y = y0; y <= y1; y++) {
    float dy = y + 0.5f - cy;
    float h = r * r - dy * dy;
    if (h < 0) continue;
    float s = sqrtf(h);
    int a = (int)lroundf(cx - s), b = (int)lroundf(cx + s);
    hline(a, y, b - a, c);
    for (int x = a + ((a + y) & 1); x < b; x += 2) pixel(x, y, mix);
  }
}

void Canvas::ring(float cx, float cy, float r, float t, uint8_t c) {
  int y0 = (int)floorf(cy - r), y1 = (int)ceilf(cy + r);
  float ri = r - t;
  for (int y = y0; y <= y1; y++)
    for (int x = (int)floorf(cx - r); x <= (int)ceilf(cx + r); x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d2 = dx * dx + dy * dy;
      if (d2 <= r * r && d2 >= ri * ri) pixel(x, y, c);
    }
}

void Canvas::fillPolygon(const float* xy, int n, uint8_t c) {
  float ymin = 1e9f, ymax = -1e9f;
  for (int i = 0; i < n; i++) { ymin = fminf(ymin, xy[2 * i + 1]); ymax = fmaxf(ymax, xy[2 * i + 1]); }
  float xs[32];
  for (int y = (int)floorf(ymin); y <= (int)ceilf(ymax); y++) {
    float sy = y + 0.5f;
    int k = 0;
    for (int i = 0; i < n && k < 32; i++) {
      float ax = xy[2 * i], ay = xy[2 * i + 1];
      float bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1];
      if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) xs[k++] = ax + (sy - ay) / (by - ay) * (bx - ax);
    }
    for (int i = 1; i < k; i++)
      for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) { float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
    for (int i = 0; i + 1 < k; i += 2) {
      int a = (int)lroundf(xs[i]), b = (int)lroundf(xs[i + 1]);
      hline(a, y, b - a, c);
    }
  }
}

void Canvas::tint(int x, int y, int w, int h, uint8_t c1, uint8_t c2, int level) {
  static const uint8_t B4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) {
      bool on = B4[(j & 3) * 4 + (i & 3)] < level;
      pixel(i, j, on ? c1 : c2);
    }
}
