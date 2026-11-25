// UTF-8 text rendering with u8g2 fonts onto the Canvas, plus word wrapping.
#pragma once
#include <string>
#include <vector>
#include "canvas.h"
#include "fonts.h"

namespace text {

// Draw UTF-8 string with its baseline at y. Returns the advance width.
int draw(Canvas& c, const uint8_t* font, int x, int y, const std::string& s, uint8_t color);
int width(const uint8_t* font, const std::string& s);
int ascent(const uint8_t* font);   // height of capital A
int descent(const uint8_t* font);  // negative, below baseline

// Right / centre aligned helpers (x is the right edge / the centre).
int drawRight(Canvas& c, const uint8_t* font, int x, int y, const std::string& s, uint8_t color);
int drawCenter(Canvas& c, const uint8_t* font, int x, int y, const std::string& s, uint8_t color);

// Greedy word wrap. If more than maxLines are needed the last line ends with "...".
std::vector<std::string> wrap(const uint8_t* font, const std::string& s, int maxWidth, int maxLines);

// Shorten to fit maxWidth, appending "..." when cut.
std::string ellipsize(const uint8_t* font, const std::string& s, int maxWidth);

// Make arbitrary UTF-8 (news, calendar) printable with Latin-1 fonts:
// typographic dashes/quotes -> ASCII, decode HTML entities, drop emoji etc.
std::string sanitize(const std::string& s);

}  // namespace text
