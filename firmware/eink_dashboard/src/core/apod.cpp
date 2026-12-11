#include "apod.h"
#include <ctype.h>
#include <string.h>
#include <algorithm>
#include "news.h"
#include "text.h"

namespace apod {
namespace {

// tags out, but without a space for inline ones: "dust lane</a>s" stays "dust lanes"
std::string plainText(const std::string& html) {
  std::string o;
  for (size_t i = 0; i < html.size(); i++) {
    if (html[i] != '<') { o += html[i]; continue; }
    size_t e = html.find('>', i);
    if (e == std::string::npos) break;
    std::string t = html.substr(i + 1, std::min<size_t>(e - i - 1, 4));
    for (auto& ch : t) ch = (char)tolower((unsigned char)ch);
    if (t.rfind("br", 0) == 0 || t.rfind("p", 0) == 0 || t.rfind("/p", 0) == 0 || t.rfind("li", 0) == 0) o += ' ';
    i = e;
  }
  return text::sanitize(o);  // entities, typographic characters, runs of spaces
}

std::string trim(std::string s) {
  size_t a = 0, b = s.size();
  while (a < b && isspace((unsigned char)s[a])) a++;
  while (b > a && isspace((unsigned char)s[b - 1])) b--;
  return s.substr(a, b - a);
}

bool isPicture(const std::string& url) {
  size_t dot = url.rfind('.');
  if (dot == std::string::npos || url.rfind("https://", 0) != 0) return false;
  std::string ext = url.substr(dot + 1);
  for (auto& ch : ext) ch = (char)tolower((unsigned char)ch);
  return ext == "jpg" || ext == "jpeg" || ext == "png";
}

}  // namespace

bool parse(const char* xml, size_t len, Apod& out) {
  out = Apod();
  std::string doc(xml, len);
  size_t a = doc.find("<item>");
  if (a == std::string::npos) return false;
  size_t b = doc.find("</item>", a);
  std::string item = doc.substr(a, b == std::string::npos ? std::string::npos : b - a);

  out.title = trim(plainText(news::tag(item, "title")));
  out.published = news::rfc822(news::tag(item, "pubDate"));
  out.credit = trim(plainText(news::tag(item, "apod:credit")));
  std::string ex = trim(plainText(news::tag(item, "apod:explanation")));
  if (ex.rfind("Explanation:", 0) == 0) ex = trim(ex.substr(12));
  out.explanation = ex;
  std::string img = trim(text::sanitize(news::tag(item, "apod:hdurl")));  // &#038; -> &
  img = img.substr(0, img.find('?'));
  // The feed now links the original under /content/dam/ (several MB, ?w= is ignored there). The same
  // file under /dynamicimage/assets/ goes through NASA's image server, which scales it.
  const std::string dam = "https://assets.science.nasa.gov/content/dam/";
  if (img.rfind(dam, 0) == 0) img = "https://assets.science.nasa.gov/dynamicimage/assets/" + img.substr(dam.size());
  if (isPicture(img)) out.image = img;
  return !out.title.empty();
}

std::string imageUrl(const Apod& a, int w, int h) {
  if (a.image.empty()) return "";
  return a.image + "?w=" + std::to_string(w) + "&h=" + std::to_string(h) + "&fit=clip";
}

bool due(const Apod& a, time_t now) { return a.published == 0 || now >= a.published + 24 * 3600; }

}  // namespace apod
