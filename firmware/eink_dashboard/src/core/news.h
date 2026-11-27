// SRF News RSS reader.
#pragma once
#include <stddef.h>
#include <string>
#include <vector>
#include "model.h"

namespace news {

std::vector<NewsItem> parseRss(const char* xml, size_t len);
// Headlines of the stories that come after `pick` in the rotation through the
// first `n` items (at most `count`), for the "Weitere Meldungen" list.
std::vector<std::string> nextHeadlines(const std::vector<NewsItem>& items, int pick, int n, int count);
// JPEG of the teaser image; SRF serves 320ws/480ws/640ws variants (16:9).
std::string imageUrl(const std::string& id, int width = 480);

}  // namespace news
