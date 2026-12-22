#ifndef IMAGEDECODER_RGBA_REGION_H
#define IMAGEDECODER_RGBA_REGION_H

#include "color_transform.h"
#include "rect.h"

#include <cstddef>
#include <cstdint>

// Writes a region of an image a codec could only decode whole: averages its
// straight RGBA pixels over sampleSize x sampleSize blocks and converts them
// with `colors`. `region` points at its first pixel, and `outRect` is its
// downsampled size.
void write_rgba_region(const uint8_t* region, size_t regionStride,
                       const ColorTransform& colors, bool hasAlpha,
                       uint8_t* outPixels, size_t outStride, Rect outRect,
                       uint32_t sampleSize);

#endif // IMAGEDECODER_RGBA_REGION_H
