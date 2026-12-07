#include "image.h"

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
  int w = 0, h = 0, n = 0;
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
