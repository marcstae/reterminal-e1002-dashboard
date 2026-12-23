// 800x480 indexed-colour canvas for the Spectra 6 panel (one byte per pixel).
// Portable C++: used by the firmware and by the desktop preview tool.
#pragma once
#include <stdint.h>

enum Col : uint8_t {
  C_BLACK = 0, C_WHITE = 1, C_YELLOW = 2, C_RED = 3, C_BLUE = 4, C_GREEN = 5,
  C_NONE = 255
};

class Canvas {
 public:
  static const int W = 800, H = 480;
  explicit Canvas(uint8_t* buf) : px(buf) {}
  uint8_t* px;

  void setClip(int x, int y, int w, int h);
  void resetClip() { cx0 = 0; cy0 = 0; cx1 = W; cy1 = H; }

  inline void pixel(int x, int y, uint8_t c) {
    if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1 || c == C_NONE) return;
    px[y * W + x] = c;
  }
  inline uint8_t get(int x, int y) const { return px[y * W + x]; }

  void fill(uint8_t c);
  void hline(int x, int y, int w, uint8_t c);
  void vline(int x, int y, int h, uint8_t c);
  void fillRect(int x, int y, int w, int h, uint8_t c);
  void rect(int x, int y, int w, int h, uint8_t c, int t = 1);
  void fillRoundRect(int x, int y, int w, int h, int r, uint8_t c);
  void roundRect(int x, int y, int w, int h, int r, uint8_t c, int t = 1);
  void line(int x0, int y0, int x1, int y1, uint8_t c);
  void dottedHline(int x, int y, int w, uint8_t c, int on = 1, int off = 2);
  // capsule-shaped thick line (round caps)
  void thickLine(float x0, float y0, float x1, float y1, float width, uint8_t c);
  // `mix`: second colour, as a checkerboard (purple from red and blue)
  void fillCircle(float cx, float cy, float r, uint8_t c, uint8_t mix = C_NONE);
  void ring(float cx, float cy, float r, float t, uint8_t c);
  void fillPolygon(const float* xy, int n, uint8_t c);
  // ordered-dither tint: `level`/16 of the pixels get c1, the rest c2 (C_NONE = keep)
  void tint(int x, int y, int w, int h, uint8_t c1, uint8_t c2, int level);

 private:
  int cx0 = 0, cy0 = 0, cx1 = W, cy1 = H;
};
