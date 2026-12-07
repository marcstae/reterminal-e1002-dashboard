#include "dither.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace dither {

Method method = LINEAR_SIERRA;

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

// linear -> sRGB byte, rounded like epdoptimize's clampByte(Math.round(...)) (thresholds: see below)
static uint8_t linearToByte(float v);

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

  if (method == EPDOPTIMIZE) {  // epdoptimize works on the sRGB image a browser canvas would hold
    uint8_t* srgb = (uint8_t*)malloc((size_t)w * h * 3);
    if (srgb) {
      for (int p = 0; p < w * h * 3; p++) srgb[p] = linearToByte(img[p]);
      epdoptimize(c, x, y, w, h, srgb);
    }
    free(srgb);
    free(img);
    return;
  }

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


// ================================================================ epdoptimize
// Port of paperlesspaper's epdoptimize (Apache-2.0): src/dither/processing.ts (dynamic range
// compression, Lab conversions), src/dither/functions/palette-gamut.ts (projection onto the palette's
// mixtures) and applyErrorDiffusion in src/dither/dither.ts. Single precision instead of Float64 (the
// ESP32-S3 has no double-precision FPU); the byte rounding of the original is kept.

namespace {

// palette "aitjcize-spectra6" (calibrated appearance) in the library's order, so ties resolve the same
struct Ink { float rgb[3]; uint8_t col; };
const Ink EPD_PAL[6] = {
    {{0x02, 0x02, 0x02}, C_BLACK}, {{0xBE, 0xC8, 0xC8}, C_WHITE}, {{0x05, 0x40, 0x9E}, C_BLUE},
    {{0x27, 0x66, 0x3C}, C_GREEN}, {{0x87, 0x13, 0x00}, C_RED},   {{0xCD, 0xCA, 0x00}, C_YELLOW},
};

float g_lin[256];  // sRGB byte -> linear
float g_thr[255];  // linear value from which the rounded sRGB byte is i + 1 (exact Math.round of the original)
bool g_tables = false;

double srgbToLinearD(double n) { return n > 0.04045 ? pow((n + 0.055) / 1.055, 2.4) : n / 12.92; }
void initTables() {
  if (g_tables) return;
  for (int i = 0; i < 256; i++) g_lin[i] = (float)srgbToLinearD(i / 255.0);
  for (int i = 0; i < 255; i++) g_thr[i] = (float)srgbToLinearD((i + 0.5) / 255.0);
  g_tables = true;
}

float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
float luma709(float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; }
float saturation(float r, float g, float b) {
  float mx = fmaxf(r, fmaxf(g, b)) / 255.0f, mn = fminf(r, fminf(g, b)) / 255.0f;
  return mx == 0 ? 0 : (mx - mn) / mx;
}
float smoothstep(float e0, float e1, float v) {
  float x = clampf((v - e0) / (e1 - e0), 0, 1);
  return x * x * (3 - 2 * x);
}
float pivot(float t) { return t > 0.008856f ? cbrtf(t) : 7.787f * t + 16.0f / 116.0f; }

void rgbToLab(const uint8_t* rgb, float lab[3]) {
  float r = g_lin[rgb[0]], g = g_lin[rgb[1]], b = g_lin[rgb[2]];
  float X = (r * 0.4124564f + g * 0.3575761f + b * 0.1804375f) * 100;
  float Y = (r * 0.2126729f + g * 0.7151522f + b * 0.072175f) * 100;
  float Z = (r * 0.0193339f + g * 0.119192f + b * 0.9503041f) * 100;
  float xn = pivot(X / 95.047f), yn = pivot(Y / 100), zn = pivot(Z / 108.883f);
  lab[0] = 116 * yn - 16;
  lab[1] = 500 * (xn - yn);
  lab[2] = 200 * (yn - zn);
}

void labToRgb(float l, float a, float b, uint8_t out[3]) {
  float y = (l + 16) / 116, x = a / 500 + y, z = y - b / 200;
  x = x > 0.206897f ? x * x * x : (x - 16.0f / 116) / 7.787f;
  y = y > 0.206897f ? y * y * y : (y - 16.0f / 116) / 7.787f;
  z = z > 0.206897f ? z * z * z : (z - 16.0f / 116) / 7.787f;
  x *= 0.95047f;
  z *= 1.08883f;
  out[0] = linearToByte(x * 3.2404542f + y * -1.5371385f + z * -0.4985314f);
  out[1] = linearToByte(x * -0.969266f + y * 1.8760108f + z * 0.041556f);
  out[2] = linearToByte(x * 0.0556434f + y * -0.2040259f + z * 1.0572252f);
}

// a lightened saturated colour must not fade (isProtectedChromaFit)
bool protectedFit(float srcLuma, const uint8_t* res, float srcSat) {
  if (srcSat < 0.16f) return true;
  if (saturation(res[0], res[1], res[2]) >= fmaxf(0.12f, srcSat * 0.72f)) return true;
  return luma709(res[0], res[1], res[2]) <= srcLuma + 4;
}

// processingPreset "balanced": dynamicRangeCompression {mode: "display", strength: 1}, accurate (Lab) path
void compressRange(uint8_t* px, int n) {
  float blackL, whiteL, lab[3];
  {  // palette endpoints: darkest / lightest by Rec. 709 luma
    int dk = 0, lt = 0;
    for (int i = 1; i < 6; i++) {
      const float* c = EPD_PAL[i].rgb;
      if (luma709(c[0], c[1], c[2]) < luma709(EPD_PAL[dk].rgb[0], EPD_PAL[dk].rgb[1], EPD_PAL[dk].rgb[2])) dk = i;
      if (luma709(c[0], c[1], c[2]) > luma709(EPD_PAL[lt].rgb[0], EPD_PAL[lt].rgb[1], EPD_PAL[lt].rgb[2])) lt = i;
    }
    uint8_t k[3], w[3];
    for (int j = 0; j < 3; j++) { k[j] = (uint8_t)EPD_PAL[dk].rgb[j]; w[j] = (uint8_t)EPD_PAL[lt].rgb[j]; }
    rgbToLab(k, lab);
    blackL = lab[0];
    rgbToLab(w, lab);
    whiteL = lab[0];
  }
  const float range = whiteL - blackL;
  if (range <= 0) return;
  for (int i = 0; i < n; i++) {
    uint8_t* p = px + i * 3;
    rgbToLab(p, lab);
    const float target = blackL + clampf(lab[0] / 100, 0, 1) * range;
    const float srcSat = saturation(p[0], p[1], p[2]);
    const float amount = 1 - smoothstep(0.18f, 0.68f, srcSat) * 0.85f;  // saturated colours keep more
    const float srcLuma = luma709(p[0], p[1], p[2]);
    uint8_t res[3];
    labToRgb(lab[0] + (target - lab[0]) * amount, lab[1], lab[2], res);
    if (target > lab[0] && !protectedFit(srcLuma, res, srcSat)) {  // labToRgbWithChromaGuard
      float lo = 0, hi = amount;
      uint8_t keep[3] = {p[0], p[1], p[2]}, cand[3];
      for (int step = 0; step < 5; step++) {
        float mid = (lo + hi) / 2;
        labToRgb(lab[0] + (target - lab[0]) * mid, lab[1], lab[2], cand);
        if (protectedFit(srcLuma, cand, srcSat)) { lo = mid; memcpy(keep, cand, 3); }
        else hi = mid;
      }
      memcpy(res, keep, 3);
    }
    memcpy(p, res, 3);
  }
}

// convex hull of the palette in RGB code values (createPaletteGamutProjector)
struct Edge { float a[3], u[3], len; };
struct Face { float a[3], u[3], v[3], n[3], uu, uv, vv, inv; };
Edge g_edges[15];
Face g_faces[20];
int g_nEdges = 0, g_nFaces = 0;
bool g_full = false, g_hull = false;

float dot3(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
void initHull() {
  if (g_hull) return;
  for (int i = 0; i < 6; i++)
    for (int j = i + 1; j < 6; j++) {
      const float* a = EPD_PAL[i].rgb;
      Edge& e = g_edges[g_nEdges++];
      for (int k = 0; k < 3; k++) { e.a[k] = a[k]; e.u[k] = EPD_PAL[j].rgb[k] - a[k]; }
      e.len = dot3(e.u, e.u);
      for (int k = j + 1; k < 6; k++) {
        float u[3], v[3], n[3];
        for (int q = 0; q < 3; q++) { u[q] = EPD_PAL[j].rgb[q] - a[q]; v[q] = EPD_PAL[k].rgb[q] - a[q]; }
        n[0] = u[1] * v[2] - u[2] * v[1];
        n[1] = u[2] * v[0] - u[0] * v[2];
        n[2] = u[0] * v[1] - u[1] * v[0];
        if (dot3(n, n) < 1e-12f) continue;
        bool pos = false, neg = false;
        for (int p = 0; p < 6; p++) {
          float d[3] = {EPD_PAL[p].rgb[0] - a[0], EPD_PAL[p].rgb[1] - a[1], EPD_PAL[p].rgb[2] - a[2]};
          float side = dot3(n, d);
          pos = pos || side > 1e-6f;
          neg = neg || side < -1e-6f;
        }
        if (pos && neg) continue;  // not a hull face
        g_full = g_full || pos || neg;
        Face& f = g_faces[g_nFaces++];
        for (int q = 0; q < 3; q++) { f.a[q] = a[q]; f.u[q] = u[q]; f.v[q] = v[q]; f.n[q] = pos ? -n[q] : n[q]; }
        f.uu = dot3(u, u);
        f.uv = dot3(u, v);
        f.vv = dot3(v, v);
        f.inv = 1 / (f.uu * f.vv - f.uv * f.uv);
      }
    }
  g_hull = true;
}

// nearest reachable mixture; colours inside the hull stay as they are
void project(const uint8_t* src, float out[3]) {
  const float r = src[0], g = src[1], b = src[2];
  out[0] = r; out[1] = g; out[2] = b;
  bool inside = g_full;
  for (int i = 0; inside && i < g_nFaces; i++) {
    const Face& f = g_faces[i];
    if (f.n[0] * (r - f.a[0]) + f.n[1] * (g - f.a[1]) + f.n[2] * (b - f.a[2]) > 1e-6f) inside = false;
  }
  if (inside) return;
  float best = INFINITY;
  auto consider = [&](float cr, float cg, float cb) {
    float dr = r - cr, dg = g - cg, db = b - cb, d = dr * dr + dg * dg + db * db;
    if (d < best) { best = d; out[0] = cr; out[1] = cg; out[2] = cb; }
  };
  for (const Ink& c : EPD_PAL) consider(c.rgb[0], c.rgb[1], c.rgb[2]);
  for (int i = 0; i < g_nEdges; i++) {
    const Edge& e = g_edges[i];
    float t = clampf(((r - e.a[0]) * e.u[0] + (g - e.a[1]) * e.u[1] + (b - e.a[2]) * e.u[2]) / e.len, 0, 1);
    consider(e.a[0] + t * e.u[0], e.a[1] + t * e.u[1], e.a[2] + t * e.u[2]);
  }
  for (int i = 0; i < g_nFaces; i++) {
    const Face& f = g_faces[i];
    float dr = r - f.a[0], dg = g - f.a[1], db = b - f.a[2];
    float du = dr * f.u[0] + dg * f.u[1] + db * f.u[2], dv = dr * f.v[0] + dg * f.v[1] + db * f.v[2];
    float beta = (du * f.vv - dv * f.uv) * f.inv, gamma = (dv * f.uu - du * f.uv) * f.inv;
    if (beta < 0 || gamma < 0 || beta + gamma > 1) continue;
    consider(f.a[0] + beta * f.u[0] + gamma * f.v[0], f.a[1] + beta * f.u[1] + gamma * f.v[1],
             f.a[2] + beta * f.u[2] + gamma * f.v[2]);
  }
}

}  // namespace

static uint8_t linearToByte(float v) {
  initTables();
  int lo = 0, hi = 255;  // number of thresholds <= v
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    if (g_thr[mid] <= v) lo = mid + 1;
    else hi = mid;
  }
  return (uint8_t)lo;
}

void epdoptimize(Canvas& c, int x, int y, int w, int h, const uint8_t* srgb) {
  if (!srgb || w <= 0 || h <= 0) return;
  initTables();
  initHull();
  uint8_t* px = (uint8_t*)malloc((size_t)w * h * 3);
  float* err = (float*)calloc((size_t)2 * w * 3, sizeof(float));  // current + next row (Floyd-Steinberg)
  if (!px || !err) { free(px); free(err); return; }
  memcpy(px, srgb, (size_t)w * h * 3);
  compressRange(px, w * h);

  static const struct { int dx, dy; float f; } FS[4] = {{1, 0, 7 / 16.0f}, {-1, 1, 3 / 16.0f}, {0, 1, 5 / 16.0f},
                                                        {1, 1, 1 / 16.0f}};
  for (int j = 0; j < h; j++) {
    float* row = err + (j & 1) * w * 3;
    const bool rev = j & 1;  // serpentine
    for (int ii = 0; ii < w; ii++) {
      const int i = rev ? w - 1 - ii : ii;
      float src[3];
      project(px + (j * w + i) * 3, src);
      const float o[3] = {src[0] + row[i * 3], src[1] + row[i * 3 + 1], src[2] + row[i * 3 + 2]};
      int best = 0;
      float bd = INFINITY;
      for (int p = 0; p < 6; p++) {
        float dr = EPD_PAL[p].rgb[0] - o[0], dg = EPD_PAL[p].rgb[1] - o[1], db = EPD_PAL[p].rgb[2] - o[2];
        float d = sqrtf(dr * dr + dg * dg + db * db);
        if (d < bd) { bd = d; best = p; }
      }
      c.pixel(x + i, y + j, EPD_PAL[best].col);
      // out-of-gamut areas cannot discharge all their error: bound the vector to one channel span
      float e[3] = {o[0] - EPD_PAL[best].rgb[0], o[1] - EPD_PAL[best].rgb[1], o[2] - EPD_PAL[best].rgb[2]};
      const float scale = 255 / fmaxf(255, fmaxf(fabsf(e[0]), fmaxf(fabsf(e[1]), fabsf(e[2]))));
      for (const auto& k : FS) {
        const int nx = i + (rev ? -k.dx : k.dx), ny = j + k.dy;
        if (nx < 0 || nx >= w || ny >= h) continue;
        float* t = err + (ny & 1) * w * 3 + nx * 3;
        for (int q = 0; q < 3; q++) t[q] += e[q] * scale * k.f;
      }
    }
    memset(row, 0, sizeof(float) * w * 3);
  }
  free(px);
  free(err);
}

}  // namespace dither
