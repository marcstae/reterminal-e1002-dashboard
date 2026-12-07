// SRF News RSS reader and story selection.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include <string>
#include <vector>
#include "model.h"

namespace news {

std::vector<NewsItem> parseRss(const char* xml, size_t len);
// helpers shared with the APOD reader: content of <name>...</name> (CDATA unwrapped), RFC 822 date -> UTC
std::string tag(const std::string& item, const char* name);
time_t rfc822(const std::string& s);
// JPEG of the teaser image; SRF serves 320ws/480ws/640ws variants (16:9).
std::string imageUrl(const std::string& id, int width = 480);

// Stable id of a story (guid, else link, else title), the same in every SRF feed.
uint32_t storyId(const NewsItem& n);

// One ranking from several feeds, each in SRF's editorial order (most important first):
// reciprocal rank fusion, so a story high up in several feeds comes first. Only news
// articles (link under /news/, no quizzes) published within maxAgeHours (0 = any age, items without
// date count as fresh), at most `pool` stories.
std::vector<NewsItem> rank(const std::vector<std::vector<NewsItem>>& feeds, time_t now, int maxAgeHours, int pool);

// Index in `pool` (ranked, best first) of the story for this refresh; `history` = ids shown so
// far, oldest first. -1 if the pool is empty.
//   look time : the most important story not shown yet among the best 2 * top; if all were
//               shown, the one of the best `top` shown longest ago (a repeat beats a weak story)
//   in between: the best story not shown yet from rank top + 1 on, else the one of those shown
//               longest ago - the important ones are kept for when someone looks
int choose(const std::vector<NewsItem>& pool, const std::vector<uint32_t>& history, bool look, int top);

// Times of day when someone usually looks at the display, local HHMM, from inclusive, to exclusive.
struct Window { int from, to; };
bool inWindows(time_t t, const Window* w, int n);

}  // namespace news
