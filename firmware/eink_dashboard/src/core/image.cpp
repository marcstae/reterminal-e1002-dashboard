#include "image.h"
#include <limits.h>

#ifdef ARDUINO_ARCH_ESP32
#include <esp32-hal-psram.h>
#define STBI_MALLOC(sz) ps_malloc(sz)
#define STBI_REALLOC(p,sz) ps_realloc(p,sz)
#define STBI_FREE(p) free(p)
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG  // NASA serves some pictures of the day as PNG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_MAX_DIMENSIONS 4096
#include "stb_image.h"

namespace image {

bool decode(const uint8_t* data, size_t len, Photo& out) {
  // stb can return partial pixels for a cut-off JPEG. Never keep them as a good cached picture.
  if (!data || len < 8 || len > INT_MAX) return false;
  if (data[0] == 0xff && data[1] == 0xd8 && (data[len - 2] != 0xff || data[len - 1] != 0xd9)) return false;
  int w = 0, h = 0, n = 0;
  // Bound the decoded working set even if the image service ignores the resize parameters.
  if (!stbi_info_from_memory(data, (int)len, &w, &h, &n) || (int64_t)w * h > 1024 * 768) return false;
  unsigned char* px = stbi_load_from_memory(data, (int)len, &w, &h, &n, 3);
  if (!px) return false;
  out.rgb = px;
  out.w = w;
  out.h = h;
  return true;
}

void release(Photo& p) {
  if (p.rgb) stbi_image_free((void*)p.rgb);
  p.rgb = nullptr;
  p.w = p.h = 0;
}

}  // namespace image
