// Draws the dashboard: rounded tiles on black (date, weather, 24 h, agenda, 4 days, SRF story, fuel) and a status line.
#pragma once
#include "canvas.h"
#include "model.h"

namespace layout {

void render(Canvas& c, const Model& m);
// Area of NASA's picture of the day in the news tile (the firmware asks for it at twice this size).
const int APOD_W = 272, APOD_H = 210;
// Full-screen message (e.g. first start without Wi-Fi).
void renderMessage(Canvas& c, const char* title, const char* body);
// Nearly blank screen with a short centred note, for long pauses (empty battery, button pause):
// little ink that could leave a residual image.
void renderNotice(Canvas& c, const char* title, const char* body);
// Weather icon for a WMO code in a square box of size s centred at (cx, cy).
void weatherIcon(Canvas& c, int code, bool day, float cx, float cy, float s);

}  // namespace layout
