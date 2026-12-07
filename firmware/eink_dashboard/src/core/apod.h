// NASA Astronomy Picture of the Day, from the feed https://science.nasa.gov/feed/apod-basic/
// (30 days, newest first, about 400 KB: the device reads only up to the first </item>).
#pragma once
#include <stddef.h>
#include <string>
#include "model.h"

namespace apod {

// The first <item> of the feed (the newest day). False if it has no title.
bool parse(const char* xml, size_t len, Apod& out);

// The picture scaled by NASA's image server to fit within w x h (whole picture, aspect kept).
std::string imageUrl(const Apod& a, int w, int h);

// The next day's picture is due (it appears at 05:05 UTC, a day after the last one).
bool due(const Apod& a, time_t now);

}  // namespace apod
