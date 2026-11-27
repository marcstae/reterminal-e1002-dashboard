// Draws the dashboard (weather, 24h chart, forecast, calendar with date, SRF news, footer).
#pragma once
#include "canvas.h"
#include "model.h"

namespace layout {

void render(Canvas& c, const Model& m);
// Full-screen message (e.g. first start without Wi-Fi).
void renderMessage(Canvas& c, const char* title, const char* body);
// Nearly blank screen with a short centred note, for long pauses (empty battery, button pause):
// little ink that could leave a residual image.
void renderNotice(Canvas& c, const char* title, const char* body);
// Weather icon for a WMO code in a square box of size s centred at (cx, cy).
void weatherIcon(Canvas& c, int code, bool day, float cx, float cy, float s);

}  // namespace layout
