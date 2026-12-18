//
// Created by len on 25/12/20.
//

#ifndef IMAGEDECODER_BORDERS_H
#define IMAGEDECODER_BORDERS_H

#include "rect.h"
#include <cstddef>
#include <cstdint>

/** A line will be considered as having content if 0.25% of it is filled. */
const float filledRatioLimit = 0.0025;

/** When the threshold is closer to 1, less content will be cropped. **/
#define THRESHOLD 0.75

const uint8_t thresholdForBlack = (uint8_t)(255.0 * THRESHOLD);

const uint8_t thresholdForWhite = (uint8_t)(255.0 - 255.0 * THRESHOLD);

/** One byte of luma per pixel, rows packed one after another. */
struct GrayPixels {
  const uint8_t* pixels;
  uint32_t width;

  uint8_t luma(uint32_t x, uint32_t y) const { return pixels[y * width + x]; }
};

/**
 * Interleaved 8-bit RGBA rows [stride] bytes apart, as decodes write them. Luma
 * is read from the colour as stored, so with premultiplied alpha a transparent
 * pixel reads as dark.
 */
struct RgbaPixels {
  const uint8_t* pixels;
  size_t stride;

  uint8_t luma(uint32_t x, uint32_t y) const {
    const uint8_t* pixel = pixels + y * stride + x * 4;
    // BT.601 weights, as libjpeg's RGB to grayscale conversion uses
    return (uint8_t)((77u * pixel[0] + 150u * pixel[1] + 29u * pixel[2] +
                      128u) >>
                     8);
  }
};

/** Finds the borders of a grayscale image. **/
Rect findBorders(uint8_t* pixels, uint32_t width, uint32_t height);

/** Finds the borders of an image of [pixels], read by their luma. **/
template <typename Pixels>
Rect findBorders(const Pixels& pixels, uint32_t width, uint32_t height);

#endif // IMAGEDECODER_BORDERS_H
