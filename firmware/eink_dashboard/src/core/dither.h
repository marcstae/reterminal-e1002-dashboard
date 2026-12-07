// Photo dithering for the Spectra 6 panel. Two methods, to compare them on the real panel:
//
// LINEAR_SIERRA, chosen by measurement (tools/dither_eval.py, S-CIELAB at 30/50 cm over SRF
// news photos and four published Spectra 6 calibrations, incl. paperlesspaper's):
//   * error diffusion in LINEAR light (how the eye actually mixes the dots)
//   * white-adapted calibrated palette = mean of the four measured panels
//   * black-point compensation into the panel's black
//   * Sierra Lite kernel, serpentine scan, light clamping, no damping/saturation boost
//
// EPDOPTIMIZE, paperlesspaper's library (github.com/paperlesspaper/epdoptimize, Apache-2.0, state of
// 29.11.2026), ported: preset "balanced" with the palette "aitjcize-spectra6" and serpentine scan as in
// its Quick Start, i.e. CIELAB lightness compressed into the palette's range (saturated colours spared),
// each colour projected onto the palette's reachable mixtures, Floyd-Steinberg in sRGB code values.
#pragma once
#include <stdint.h>
#include "canvas.h"

namespace dither {

enum Method : uint8_t { LINEAR_SIERRA = 0, EPDOPTIMIZE = 1 };
extern Method method;  // default LINEAR_SIERRA; the firmware sets DITHER_METHOD from config.h

// Panel colours as the eye sees them (linear RGB, white = 1), order = Col enum.
extern const float PANEL_LIN[6][3];

// Centre-crop + area-resample `rgb` (sw x sh, RGB888) to w x h and dither it
// into the canvas at (x, y) with `method`.
void photo(Canvas& c, int x, int y, int w, int h, const uint8_t* rgb, int sw, int sh);

// epdoptimize's dithering of an sRGB image already at its final size (w x h, RGB888) into the canvas.
void epdoptimize(Canvas& c, int x, int y, int w, int h, const uint8_t* srgb);

// Realistic sRGB appearance of a palette index (for the desktop preview).
void appearance(uint8_t idx, uint8_t out[3]);

}  // namespace dither
