// Photo dithering for the Spectra 6 panel.
//
// Chosen by measurement (tools/dither_eval.py, S-CIELAB at 30/50 cm over SRF
// news photos and four published Spectra 6 calibrations, incl. paperlesspaper's):
//   * error diffusion in LINEAR light (how the eye actually mixes the dots)
//   * white-adapted calibrated palette = mean of the four measured panels
//   * black-point compensation into the panel's black
//   * Sierra Lite kernel, serpentine scan, light clamping, no damping/saturation boost
#pragma once
#include <stdint.h>
#include "canvas.h"

namespace dither {

// Panel colours as the eye sees them (linear RGB, white = 1), order = Col enum.
extern const float PANEL_LIN[6][3];

// Centre-crop + area-resample `rgb` (sw x sh, RGB888) to w x h and dither it
// into the canvas at (x, y).
void photo(Canvas& c, int x, int y, int w, int h, const uint8_t* rgb, int sw, int sh);

// Realistic sRGB appearance of a palette index (for the desktop preview).
void appearance(uint8_t idx, uint8_t out[3]);

}  // namespace dither
