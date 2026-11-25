// Draws the dashboard (date, weather, 24h chart, forecast, calendar, SRF news).
#pragma once
#include "canvas.h"
#include "model.h"

namespace layout {

void render(Canvas& c, const Model& m);
// Full-screen message (e.g. first start without Wi-Fi).
void renderMessage(Canvas& c, const char* title, const char* body);
// Weather icon for a WMO code in a square box of size s centred at (cx, cy).
void weatherIcon(Canvas& c, int code, bool day, float cx, float cy, float s);

}  // namespace layout
