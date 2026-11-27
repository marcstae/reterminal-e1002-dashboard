// Glyph decoder adapted from U8g2_for_Adafruit_GFX (https://github.com/olikraus/U8g2_for_Adafruit_GFX)
// Copyright (c) 2018, olikraus@gmail.com — BSD-2-Clause. Reduced to direction 0, transparent mode,
// drawing onto our indexed Canvas instead of Adafruit_GFX.
#include "text.h"
#include <string.h>
#include <stdlib.h>

namespace {

struct FontInfo {
  uint8_t glyph_cnt, bbx_mode, bits_per_0, bits_per_1;
  uint8_t bits_per_char_width, bits_per_char_height, bits_per_char_x, bits_per_char_y, bits_per_delta_x;
  int8_t max_char_width, max_char_height, x_offset, y_offset;
  int8_t ascent_A, descent_g, ascent_para, descent_para;
  uint16_t start_pos_upper_A, start_pos_lower_a, start_pos_unicode;
};

struct Decode {
  const uint8_t* ptr;
  int16_t target_x, target_y;
  int8_t x, y, glyph_width, glyph_height;
  uint8_t bit_pos;
};

inline uint16_t getWord(const uint8_t* f, int off) { return (uint16_t)(f[off] << 8) | f[off + 1]; }

void readInfo(FontInfo& fi, const uint8_t* f) {
  fi.glyph_cnt = f[0]; fi.bbx_mode = f[1]; fi.bits_per_0 = f[2]; fi.bits_per_1 = f[3];
  fi.bits_per_char_width = f[4]; fi.bits_per_char_height = f[5]; fi.bits_per_char_x = f[6];
  fi.bits_per_char_y = f[7]; fi.bits_per_delta_x = f[8];
  fi.max_char_width = (int8_t)f[9]; fi.max_char_height = (int8_t)f[10];
  fi.x_offset = (int8_t)f[11]; fi.y_offset = (int8_t)f[12];
  fi.ascent_A = (int8_t)f[13]; fi.descent_g = (int8_t)f[14];
  fi.ascent_para = (int8_t)f[15]; fi.descent_para = (int8_t)f[16];
  fi.start_pos_upper_A = getWord(f, 17); fi.start_pos_lower_a = getWord(f, 19);
  fi.start_pos_unicode = getWord(f, 21);
}

uint8_t getBits(Decode& d, uint8_t cnt) {
  uint8_t val = *d.ptr;
  uint8_t bp = d.bit_pos;
  val >>= bp;
  uint8_t bpc = bp + cnt;
  if (bpc >= 8) {
    uint8_t s = 8 - bp;
    d.ptr++;
    val |= (uint8_t)(*d.ptr << s);
    bpc -= 8;
  }
  val &= (1U << cnt) - 1;
  d.bit_pos = bpc;
  return val;
}

int8_t getSignedBits(Decode& d, uint8_t cnt) {
  int8_t v = (int8_t)getBits(d, cnt);
  int8_t s = 1;
  s <<= (cnt - 1);
  return v - s;
}

const uint8_t* glyphData(const uint8_t* font, const FontInfo& fi, uint16_t enc) {
  const uint8_t* f = font + 23;
  if (enc <= 255) {
    if (enc >= 'a') f += fi.start_pos_lower_a;
    else if (enc >= 'A') f += fi.start_pos_upper_A;
    for (;;) {
      if (f[1] == 0) break;
      if (f[0] == enc) return f + 2;
      f += f[1];
    }
  } else {
    f += fi.start_pos_unicode;
    const uint8_t* lut = f;
    uint16_t e;
    do {
      f += getWord(lut, 0);
      e = getWord(lut, 2);
      lut += 4;
    } while (e < enc);
    for (;;) {
      e = (uint16_t)(f[0] << 8) | f[1];
      if (e == 0) break;
      if (e == enc) return f + 3;
      f += f[2];
    }
  }
  return nullptr;
}

void decodeLen(Canvas* c, Decode& d, uint8_t len, bool fg, uint8_t color) {
  uint8_t cnt = len, lx = d.x, ly = d.y;
  for (;;) {
    uint8_t rem = d.glyph_width - lx;
    uint8_t cur = cnt < rem ? cnt : rem;
    if (cur > 0 && fg && c) c->hline(d.target_x + lx, d.target_y + ly, cur, color);
    if (cnt < rem) break;
    cnt -= rem;
    lx = 0;
    ly++;
  }
  lx += cnt;
  d.x = lx;
  d.y = ly;
}

// Draws (if c != null) and returns the x advance of one glyph.
int drawGlyph(Canvas* c, const uint8_t* font, const FontInfo& fi, int x, int y, uint16_t enc, uint8_t color) {
  const uint8_t* g = glyphData(font, fi, enc);
  if (!g) return 0;
  Decode d;
  d.ptr = g; d.bit_pos = 0;
  d.glyph_width = getBits(d, fi.bits_per_char_width);
  d.glyph_height = getBits(d, fi.bits_per_char_height);
  int8_t gx = getSignedBits(d, fi.bits_per_char_x);
  int8_t gy = getSignedBits(d, fi.bits_per_char_y);
  int8_t dx = getSignedBits(d, fi.bits_per_delta_x);
  if (!c) return dx;
  if (d.glyph_width > 0) {
    d.target_x = x + gx;
    d.target_y = y - (d.glyph_height + gy);
    d.x = 0; d.y = 0;
    for (;;) {
      uint8_t a = getBits(d, fi.bits_per_0);
      uint8_t b = getBits(d, fi.bits_per_1);
      do {
        decodeLen(c, d, a, false, color);
        decodeLen(c, d, b, true, color);
      } while (getBits(d, 1) != 0);
      if (d.y >= d.glyph_height) break;
    }
  }
  return dx;
}

// Decode next UTF-8 code point; advances i. Invalid bytes are returned as Latin-1.
uint32_t nextCp(const std::string& s, size_t& i) {
  uint8_t b = (uint8_t)s[i++];
  if (b < 0x80) return b;
  int n = (b >= 0xF0) ? 3 : (b >= 0xE0) ? 2 : (b >= 0xC0) ? 1 : 0;
  if (n == 0) return b;
  uint32_t cp = b & (0x3F >> n);
  for (int k = 0; k < n && i < s.size(); k++) {
    uint8_t cb = (uint8_t)s[i];
    if ((cb & 0xC0) != 0x80) break;
    cp = (cp << 6) | (cb & 0x3F);
    i++;
  }
  return cp;
}

void appendUtf8(std::string& o, uint32_t cp) {
  if (cp < 0x80) o += (char)cp;
  else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
  else if (cp < 0x10000) {
    o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F));
  } else {
    o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F));
    o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F));
  }
}

int run(Canvas* c, const uint8_t* font, int x, int y, const std::string& s, uint8_t color) {
  FontInfo fi;
  readInfo(fi, font);
  int sum = 0;
  size_t i = 0;
  while (i < s.size()) {
    uint32_t cp = nextCp(s, i);
    if (cp > 0xFFFF) continue;
    int adv = drawGlyph(c, font, fi, x + sum, y, (uint16_t)cp, color);
    sum += adv;
  }
  return sum;
}

}  // namespace

namespace text {

int draw(Canvas& c, const uint8_t* font, int x, int y, const std::string& s, uint8_t color) {
  return run(&c, font, x, y, s, color);
}
int width(const uint8_t* font, const std::string& s) { return run(nullptr, font, 0, 0, s, 0); }
int ascent(const uint8_t* font) { return (int8_t)font[13]; }
int descent(const uint8_t* font) { return (int8_t)font[14]; }

int drawRight(Canvas& c, const uint8_t* font, int x, int y, const std::string& s, uint8_t color) {
  int w = width(font, s);
  draw(c, font, x - w, y, s, color);
  return w;
}
int drawCenter(Canvas& c, const uint8_t* font, int x, int y, const std::string& s, uint8_t color) {
  int w = width(font, s);
  draw(c, font, x - w / 2, y, s, color);
  return w;
}

std::string ellipsize(const uint8_t* font, const std::string& s, int maxWidth) {
  if (width(font, s) <= maxWidth) return s;
  std::string t = s;
  while (!t.empty()) {
    // drop one UTF-8 code point from the end
    size_t k = t.size() - 1;
    while (k > 0 && ((uint8_t)t[k] & 0xC0) == 0x80) k--;
    t.erase(k);
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (width(font, t + "...") <= maxWidth) return t + "...";
  }
  return "...";
}

std::vector<std::string> wrap(const uint8_t* font, const std::string& s, int maxWidth, int maxLines) {
  std::vector<std::string> words;
  std::string cur;
  // a dash between words stays with the word before it, so no line starts with "-"
  auto push = [&]() {
    if (cur.empty()) return;
    if (cur == "-" && !words.empty()) words.back() += " -";
    else words.push_back(cur);
    cur.clear();
  };
  for (char ch : s) {
    if (ch == ' ' || ch == '\n' || ch == '\t') push();
    else cur += ch;
  }
  push();

  std::vector<std::string> lines;
  std::string line;
  size_t wi = 0;
  for (; wi < words.size(); wi++) {
    std::string cand = line.empty() ? words[wi] : line + " " + words[wi];
    if (width(font, cand) <= maxWidth) { line = cand; continue; }
    if (line.empty()) { line = ellipsize(font, words[wi], maxWidth); continue; }  // single overlong word
    lines.push_back(line);
    line = words[wi];
    if ((int)lines.size() == maxLines) break;
  }
  if ((int)lines.size() < maxLines && !line.empty()) { lines.push_back(line); wi = words.size(); }
  if (wi < words.size() && !lines.empty()) {
    // truncated: the remaining text never fits, so ellipsize() cuts and appends "..."
    std::string rest = lines.back();
    for (size_t k = wi; k < words.size(); k++) rest += " " + words[k];
    lines.back() = ellipsize(font, rest, maxWidth);
  }
  return lines;
}

std::string sanitize(const std::string& in) {
  // 1) HTML entities
  std::string s;
  s.reserve(in.size());
  for (size_t i = 0; i < in.size(); i++) {
    if (in[i] == '&') {
      size_t semi = in.find(';', i);
      if (semi != std::string::npos && semi - i <= 10) {
        std::string ent = in.substr(i + 1, semi - i - 1);
        uint32_t cp = 0;
        if (ent == "amp") cp = '&';
        else if (ent == "lt") cp = '<';
        else if (ent == "gt") cp = '>';
        else if (ent == "quot") cp = '"';
        else if (ent == "apos") cp = '\'';
        else if (ent == "nbsp") cp = ' ';
        else if (ent.size() > 1 && ent[0] == '#') {
          cp = (ent[1] == 'x' || ent[1] == 'X') ? strtoul(ent.c_str() + 2, nullptr, 16)
                                                : strtoul(ent.c_str() + 1, nullptr, 10);
        }
        if (cp) { appendUtf8(s, cp); i = semi; continue; }
      }
    }
    s += in[i];
  }
  // 2) map code points outside Latin-1 to something the fonts can show
  std::string o;
  o.reserve(s.size());
  size_t i = 0;
  bool lastSpace = false;
  while (i < s.size()) {
    uint32_t cp = nextCp(s, i);
    const char* rep = nullptr;
    switch (cp) {
      case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: rep = "-"; break;
      case 0x2018: case 0x2019: case 0x201A: case 0x2032: rep = "'"; break;
      case 0x201C: case 0x201D: case 0x201E: case 0x2033: rep = "\""; break;
      case 0x2039: rep = "<"; break;
      case 0x203A: rep = ">"; break;
      case 0x2026: rep = "..."; break;
      case 0x20AC: rep = "EUR"; break;
      case 0x2022: case 0x00B7: rep = "\xC2\xB7"; break;
      case '\r': case '\n': case '\t': case 0x00A0: case 0x2002: case 0x2003: case 0x2009: case 0x200A: case 0x202F:
        rep = " "; break;
      case 0x200B: case 0x200C: case 0x200D: case 0xFE0F: rep = ""; break;
      default: break;
    }
    if (rep) {
      if (rep[0] == ' ' && rep[1] == 0) {
        if (!lastSpace && !o.empty()) o += ' ';
        lastSpace = true;
      } else { o += rep; if (*rep) lastSpace = false; }
      continue;
    }
    if (cp == ' ') { if (!lastSpace && !o.empty()) o += ' '; lastSpace = true; continue; }
    if (cp < 0x20 || cp > 0xFF) continue;  // emoji, CJK etc. -> drop
    appendUtf8(o, cp);
    lastSpace = false;
  }
  while (!o.empty() && o.back() == ' ') o.pop_back();
  return o;
}

}  // namespace text
