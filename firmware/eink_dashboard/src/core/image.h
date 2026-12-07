// JPEG and PNG decoding (stb_image, public domain) into an RGB888 Photo.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "model.h"

namespace image {

bool decode(const uint8_t* data, size_t len, Photo& out);
void release(Photo& p);

}  // namespace image
