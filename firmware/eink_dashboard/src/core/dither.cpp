#include "dither.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace dither {

// mean of the white-adapted paperlesspaper / aitjcize / boeber / legacy calibrations
const float PANEL_LIN[6][3] = {
    {0.01546f, 0.01723f, 0.02048f},  // black
    {1.00000f, 1.00000f, 1.00000f},  // white
    {1.10198f, 0.94685f, 0.03171f},  // yellow
    {0.62439f, 0.03525f, 0.02925f},  // red
    {0.03376f, 0.12923f, 0.69582f},  // blue
    {0.03075f, 0.19863f, 0.04282f},  // green
};

// un-adapted mean (what a camera would see under neutral light), sRGB
static const uint8_t APPEARANCE[6][3] = {
    {0x19, 0x1c, 0x1f}, {0xce, 0xd4, 0xd4}, {0xd7, 0xcf, 0x2a},
    {0xab, 0x2a, 0x26}, {0x28, 0x53, 0xb5}, {0x22, 0x64, 0x2d},
};

void appearance(uint8_t idx, uint8_t out[3]) {
  if (idx > 5) idx = 1;
  memcpy(out, APPEARANCE[idx], 3);
}

static float s2l(int v) {
  float c = v / 255.0f;
  return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

// 1-D area (box) resampling with fractional coverage: src n samples -> dst m samples,
// reading src[off + k*stride].
static void resample1d(const float* src, int n0, int n, int stride, float* dst, int m, int dstride) {
  float scale = (float)n / m;
  for (int j = 0; j < m; j++) {
    float a = j * scale, b = (j + 1) * scale, acc = 0, wsum = 0;
    for (int k = (int)floorf(a); k < (int)ceilf(b) && k < n; k++) {
      float w = fminf(b, k + 1.0f) - fmaxf(a, (float)k);
      if (w <= 0) continue;
      acc += src[(n0 + k) * stride] * w;
      wsum += w;
    }
    dst[j * dstride] = wsum > 0 ? acc / wsum : 0;
  }
}

void photo(Canvas& c, int x, int y, int w, int h, const uint8_t* rgb, int sw, int sh) {
  if (!rgb || w <= 0 || h <= 0) return;
  float lut[256];
  for (int i = 0; i < 256; i++) lut[i] = s2l(i);

  // centre crop to the target aspect ratio
  int cx0 = 0, cy0 = 0, cw = sw, ch = sh;
  if ((float)sw / sh > (float)w / h) { cw = (int)lroundf(sh * (float)w / h); cx0 = (sw - cw) / 2; }
  else { ch = (int)lroundf(sw * (float)h / w); cy0 = (sh - ch) / 2; }

  // linearise the crop, resample horizontally then vertically
  float* lin = (float*)malloc(sizeof(float) * cw * ch * 3);
  float* tmp = (float*)malloc(sizeof(float) * w * ch * 3);
  float* img = (float*)malloc(sizeof(float) * w * h * 3);
  if (!lin || !tmp || !img) { free(lin); free(tmp); free(img); return; }
  for (int j = 0; j < ch; j++)
    for (int i = 0; i < cw; i++)
      for (int k = 0; k < 3; k++) lin[(j * cw + i) * 3 + k] = lut[rgb[((cy0 + j) * sw + cx0 + i) * 3 + k]];
  for (int j = 0; j < ch; j++)
    for (int k = 0; k < 3; k++) resample1d(lin + j * cw * 3 + k, 0, cw, 3, tmp + j * w * 3 + k, w, 3);
  for (int i = 0; i < w; i++)
    for (int k = 0; k < 3; k++) resample1d(tmp + i * 3 + k, 0, ch, w * 3, img + i * 3 + k, h, w * 3);
  free(lin);
  free(tmp);

  // black-point compensation into the panel's darkest colour
  for (int p = 0; p < w * h; p++)
    for (int k = 0; k < 3; k++) img[p * 3 + k] = PANEL_LIN[0][k] + (1.0f - PANEL_LIN[0][k]) * img[p * 3 + k];

  // Sierra Lite error diffusion (2/4 right, 1/4 down-left, 1/4 down), serpentine
  for (int j = 0; j < h; j++) {
    bool rev = j & 1;
    for (int ii = 0; ii < w; ii++) {
      int i = rev ? w - 1 - ii : ii;
      float* px = img + (j * w + i) * 3;
      float v[3];
      for (int k = 0; k < 3; k++) v[k] = fminf(fmaxf(px[k], -0.1f), 1.1f);
      int best = 0;
      float bd = 1e30f;
      for (int p = 0; p < 6; p++) {
        float d0 = v[0] - PANEL_LIN[p][0], d1 = v[1] - PANEL_LIN[p][1], d2 = v[2] - PANEL_LIN[p][2];
        float d = d0 * d0 + d1 * d1 + d2 * d2;
        if (d < bd) { bd = d; best = p; }
      }
      c.pixel(x + i, y + j, (uint8_t)best);
      float e[3];
      for (int k = 0; k < 3; k++) e[k] = v[k] - PANEL_LIN[best][k];
      int dx = rev ? -1 : 1;
      if (i + dx >= 0 && i + dx < w)
        for (int k = 0; k < 3; k++) img[(j * w + i + dx) * 3 + k] += e[k] * 0.5f;
      if (j + 1 < h) {
        if (i - dx >= 0 && i - dx < w)
          for (int k = 0; k < 3; k++) img[((j + 1) * w + i - dx) * 3 + k] += e[k] * 0.25f;
        for (int k = 0; k < 3; k++) img[((j + 1) * w + i) * 3 + k] += e[k] * 0.25f;
      }
    }
  }
  free(img);
}

}  // namespace dither
