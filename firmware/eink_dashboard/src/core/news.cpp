#include "news.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include "text.h"
#include "timeutil.h"

namespace news {

std::string tag(const std::string& item, const char* name) {
  std::string open = std::string("<") + name + ">", close = std::string("</") + name + ">";
  size_t a = item.find(open);
  if (a == std::string::npos) return "";
  a += open.size();
  size_t b = item.find(close, a);
  if (b == std::string::npos) return "";
  while (a < b && isspace((unsigned char)item[a])) a++;  // CDATA may sit on its own line
  while (b > a && isspace((unsigned char)item[b - 1])) b--;
  std::string v = item.substr(a, b - a);
  if (v.compare(0, 9, "<![CDATA[") == 0 && v.size() >= 12 && v.compare(v.size() - 3, 3, "]]>") == 0)
    v = v.substr(9, v.size() - 12);
  return v;
}

namespace {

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

// RFC 822 date as in RSS: "Fri, 27 Nov 2026 11:55:39 +0100" -> UTC; 0 if unreadable
time_t rfc822(const std::string& s) {
  static const char* MON = "JanFebMarAprMayJunJulAugSepOctNovDec";
  size_t c = s.find(',');
  const char* p = s.c_str() + (c == std::string::npos ? 0 : c + 1);
  int d, y, h, mi, sec = 0;
  char mon[4] = {0}, zone[8] = {0};
  if (sscanf(p, "%d %3s %d %d:%d:%d %7s", &d, mon, &y, &h, &mi, &sec, zone) < 5) return 0;
  const char* m = strstr(MON, mon);
  if (!m || strlen(mon) != 3) return 0;
  time_t t = tu::utcMake(y, (int)(m - MON) / 3 + 1, d, h, mi, sec);
  if ((zone[0] == '+' || zone[0] == '-') && strlen(zone) == 5) {
    int off = atoi(zone + 1);
    off = (off / 100) * 3600 + (off % 100) * 60;
    t -= zone[0] == '+' ? off : -off;
  }
  return t;
}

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
    n.guid = tag(item, "guid");
    n.published = rfc822(tag(item, "pubDate"));
    std::string desc = text::sanitize(tag(item, "description"));  // decodes &lt;img ...&gt;
    size_t img = desc.find("/images/");
    size_t ws = img == std::string::npos ? img : desc.find("ws/", img);
    if (ws != std::string::npos) {
      size_t s = ws + 3, e = desc.find('.', s);
      if (e != std::string::npos && e > s && e - s < 24 &&
          desc.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-", s) == e)
        n.imageId = desc.substr(s, e - s);
    }
    n.lead = text::sanitize(stripTags(desc));
    if (!n.title.empty()) out.push_back(n);
  }
  return out;
}

uint32_t storyId(const NewsItem& n) {
  const std::string& key = !n.guid.empty() ? n.guid : !n.link.empty() ? n.link : n.title;
  uint32_t h = 2166136261u;  // FNV-1a
  for (unsigned char c : key) { h ^= c; h *= 16777619u; }
  return h;
}

std::vector<NewsItem> rank(const std::vector<std::vector<NewsItem>>& feeds, time_t now, int maxAgeHours, int pool) {
  const float K = 4;  // fusion constant: small = the very top of each feed weighs more
  struct Cand { NewsItem item; uint32_t id; float score; int first; };
  std::vector<Cand> cands;
  int order = 0;
  for (auto& feed : feeds) {
    int r = 0;
    for (auto& n : feed) {
      if (n.link.find("/news/") == std::string::npos) continue;  // no sport, culture, guides
      std::string link = n.link;
      for (auto& ch : link) ch = (char)tolower((unsigned char)ch);
      if (link.find("quiz") != std::string::npos) continue;  // "Newsquiz der Woche" is no news
      if (maxAgeHours > 0 && n.published && now - n.published > maxAgeHours * 3600) continue;
      uint32_t id = storyId(n);
      float s = 1.0f / (K + r++);
      auto it = std::find_if(cands.begin(), cands.end(), [&](const Cand& c) { return c.id == id; });
      if (it == cands.end()) cands.push_back({n, id, s, order++});
      else it->score += s;
    }
  }
  std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
    return a.score != b.score ? a.score > b.score : a.first < b.first;
  });
  std::vector<NewsItem> out;
  for (auto& c : cands) {
    if ((int)out.size() == pool) break;
    out.push_back(c.item);
  }
  return out;
}

namespace {
int lastShown(const std::vector<uint32_t>& history, uint32_t id) {  // position, -1 = never
  for (int k = (int)history.size() - 1; k >= 0; k--)
    if (history[k] == id) return k;
  return -1;
}
// best-ranked story in [from, to) not shown yet, -1 if none
int firstNew(const std::vector<NewsItem>& pool, const std::vector<uint32_t>& history, int from, int to) {
  for (int i = from; i < to && i < (int)pool.size(); i++)
    if (lastShown(history, storyId(pool[i])) < 0) return i;
  return -1;
}
// story in [from, to) shown longest ago, -1 if the range is empty
int longestAgo(const std::vector<NewsItem>& pool, const std::vector<uint32_t>& history, int from, int to) {
  int best = -1, bestSeen = 1 << 30;
  for (int i = from; i < to && i < (int)pool.size(); i++) {
    int seen = lastShown(history, storyId(pool[i]));
    if (seen < bestSeen) { bestSeen = seen; best = i; }
  }
  return best;
}
}  // namespace

int choose(const std::vector<NewsItem>& pool, const std::vector<uint32_t>& history, bool look, int top) {
  const int n = (int)pool.size();
  if (n == 0) return -1;
  if (top <= 0 || top >= n) top = n;
  int i;
  if (look) {
    if ((i = firstNew(pool, history, 0, 2 * top)) >= 0) return i;
    return longestAgo(pool, history, 0, top);
  }
  if ((i = firstNew(pool, history, top, n)) >= 0) return i;
  if ((i = longestAgo(pool, history, top, n)) >= 0) return i;
  return longestAgo(pool, history, 0, n);  // pool not bigger than `top`
}

bool inWindows(time_t t, const Window* w, int n) {
  struct tm lt;
  localtime_r(&t, &lt);
  int hhmm = lt.tm_hour * 100 + lt.tm_min;
  for (int i = 0; i < n; i++)
    if (hhmm >= w[i].from && hhmm < w[i].to) return true;
  return false;
}

std::string imageUrl(const std::string& id, int width) {
  if (id.empty()) return "";
  return "https://www.srf.ch/static/cms/images/" + std::to_string(width) + "ws/" + id + ".jpg";
}

}  // namespace news
