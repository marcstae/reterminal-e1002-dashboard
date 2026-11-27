#include "news.h"
#include "text.h"

namespace news {
namespace {

std::string tag(const std::string& item, const char* name) {
  std::string open = std::string("<") + name + ">", close = std::string("</") + name + ">";
  size_t a = item.find(open);
  if (a == std::string::npos) return "";
  a += open.size();
  size_t b = item.find(close, a);
  if (b == std::string::npos) return "";
  std::string v = item.substr(a, b - a);
  if (v.compare(0, 9, "<![CDATA[") == 0 && v.size() >= 12) v = v.substr(9, v.size() - 12);
  return v;
}

std::string stripTags(const std::string& s) {
  std::string o;
  bool in = false;
  for (char c : s) {
    if (c == '<') in = true;
    else if (c == '>') { in = false; o += ' '; }
    else if (!in) o += c;
  }
  return o;
}

}  // namespace

std::vector<NewsItem> parseRss(const char* xml, size_t len) {
  std::vector<NewsItem> out;
  std::string doc(xml, len);
  size_t pos = 0;
  while (true) {
    size_t a = doc.find("<item>", pos);
    if (a == std::string::npos) break;
    size_t b = doc.find("</item>", a);
    if (b == std::string::npos) break;
    std::string item = doc.substr(a, b - a);
    pos = b + 7;

    NewsItem n;
    std::string title = tag(item, "title");
    // SRF headlines read "Kicker – Headline"; split at the first en dash.
    const std::string dash = " \xE2\x80\x93 ";
    size_t d = title.find(dash);
    if (d != std::string::npos && d < 60) {
      n.kicker = text::sanitize(title.substr(0, d));
      n.title = text::sanitize(title.substr(d + dash.size()));
    } else {
      n.title = text::sanitize(title);
    }
    n.link = tag(item, "link");
    std::string desc = text::sanitize(tag(item, "description"));  // decodes &lt;img ...&gt;
    size_t img = desc.find("/images/");
    size_t ws = img == std::string::npos ? img : desc.find("ws/", img);
    if (ws != std::string::npos) {
      size_t s = ws + 3, e = desc.find('.', s);
      if (e != std::string::npos && e - s < 24) n.imageId = desc.substr(s, e - s);
    }
    n.lead = text::sanitize(stripTags(desc));
    if (!n.title.empty()) out.push_back(n);
  }
  return out;
}

std::vector<std::string> nextHeadlines(const std::vector<NewsItem>& items, int pick, int n, int count) {
  std::vector<std::string> out;
  if (n > (int)items.size()) n = (int)items.size();
  for (int k = 1; k < n && (int)out.size() < count; k++) out.push_back(items[(pick + k) % n].title);
  return out;
}

std::string imageUrl(const std::string& id, int width) {
  return "https://www.srf.ch/static/cms/images/" + std::to_string(width) + "ws/" + id + ".jpg";
}

}  // namespace news
