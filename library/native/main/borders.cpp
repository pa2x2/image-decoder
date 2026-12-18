//
// Created by len on 25/12/20.
//

#include "borders.h"
#include <cmath>

namespace {

template <typename Pixels>
bool isBlackPixel(const Pixels& pixels, uint32_t x, uint32_t y) {
  return pixels.luma(x, y) < thresholdForBlack;
}

template <typename Pixels>
bool isWhitePixel(const Pixels& pixels, uint32_t x, uint32_t y) {
  return pixels.luma(x, y) > thresholdForWhite;
}

template <typename Pixels>
using PixelTest = bool (*)(const Pixels&, uint32_t, uint32_t);

/** Return the first x position where there is a substantial amount of fill,
 * starting the search from the left. */
template <typename Pixels>
uint32_t findBorderLeft(const Pixels& pixels, uint32_t width, uint32_t height,
                        uint32_t top, uint32_t bottom) {
  int x, y;
  const auto filledLimit = (uint32_t)round(height * filledRatioLimit / 2);

  // Scan first line to detect dominant color
  uint32_t whitePixels = 0;
  uint32_t blackPixels = 0;

  for (y = top; y < bottom; y += 2) {
    if (isBlackPixel(pixels, 0, y)) {
      blackPixels++;
    } else if (isWhitePixel(pixels, 0, y)) {
      whitePixels++;
    }
  }

  PixelTest<Pixels> detectFunc = isBlackPixel<Pixels>;
  if (whitePixels > filledLimit && blackPixels > filledLimit) {
    // Mixed fill found... don't crop anything
    return 0;
  } else if (blackPixels > filledLimit) {
    detectFunc = isWhitePixel<Pixels>;
  }

  // Scan vertical lines in search of filled lines
  for (x = 1; x < width; x++) {
    uint32_t filledCount = 0;

    for (y = top; y < bottom; y += 2) {
      if (detectFunc(pixels, x, y)) {
        filledCount++;
      }
    }

    if (filledCount > filledLimit) {
      // This line contains enough fill
      return x;
    }
  }

  // No fill found... don't crop anything
  return 0;
}

/** Return the first x position where there is a substantial amount of fill,
 * starting the search from the right. */
template <typename Pixels>
uint32_t findBorderRight(const Pixels& pixels, uint32_t width, uint32_t height,
                         uint32_t top, uint32_t bottom) {
  int x, y;
  const auto filledLimit = (uint32_t)round(height * filledRatioLimit / 2);

  // Scan first line to detect dominant color
  uint32_t whitePixels = 0;
  uint32_t blackPixels = 0;

  uint32_t lastX = width - 1;
  for (y = top; y < bottom; y += 2) {
    if (isBlackPixel(pixels, lastX, y)) {
      blackPixels++;
    } else if (isWhitePixel(pixels, lastX, y)) {
      whitePixels++;
    }
  }

  PixelTest<Pixels> detectFunc = isBlackPixel<Pixels>;
  if (whitePixels > filledLimit && blackPixels > filledLimit) {
    // Mixed fill found... don't crop anything
    return width;
  } else if (blackPixels > filledLimit) {
    detectFunc = isWhitePixel<Pixels>;
  }

  // Scan vertical lines in search of filled lines
  for (x = width - 2; x > 0; x--) {
    uint32_t filledCount = 0;

    for (y = top; y < bottom; y += 2) {
      if (detectFunc(pixels, x, y)) {
        filledCount++;
      }
    }

    if (filledCount > filledLimit) {
      // This line contains enough fill
      return x + 1;
    }
  }

  // No fill found... don't crop anything
  return width;
}

/** Return the first y position where there is a substantial amount of fill,
 * starting the search from the top. */
template <typename Pixels>
uint32_t findBorderTop(const Pixels& pixels, uint32_t width, uint32_t height) {
  int x, y;
  const auto filledLimit = (uint32_t)round(width * filledRatioLimit / 2);

  // Scan first line to detect dominant color
  uint32_t whitePixels = 0;
  uint32_t blackPixels = 0;

  for (x = 0; x < width; x += 2) {
    if (isBlackPixel(pixels, x, 0)) {
      blackPixels++;
    } else if (isWhitePixel(pixels, x, 0)) {
      whitePixels++;
    }
  }

  PixelTest<Pixels> detectFunc = isBlackPixel<Pixels>;
  if (whitePixels > filledLimit && blackPixels > filledLimit) {
    // Mixed fill found... don't crop anything
    return 0;
  } else if (blackPixels > filledLimit) {
    detectFunc = isWhitePixel<Pixels>;
  }

  // Scan horizontal lines in search of filled lines
  for (y = 1; y < height; y++) {
    uint32_t filledCount = 0;

    for (x = 0; x < width; x += 2) {
      if (detectFunc(pixels, x, y)) {
        filledCount++;
      }
    }

    if (filledCount > filledLimit) {
      // This line contains enough fill
      return y;
    }
  }

  // No fill found... don't crop anything
  return 0;
}

/** Return the first y position where there is a substantial amount of fill,
 * starting the search from the bottom. */
template <typename Pixels>
uint32_t findBorderBottom(const Pixels& pixels, uint32_t width,
                          uint32_t height) {
  int x, y;
  const auto filledLimit = (uint32_t)round(width * filledRatioLimit / 2);

  // Scan first line to detect dominant color
  uint32_t whitePixels = 0;
  uint32_t blackPixels = 0;
  uint32_t lastY = height - 1;

  for (x = 0; x < width; x += 2) {
    if (isBlackPixel(pixels, x, lastY)) {
      blackPixels++;
    } else if (isWhitePixel(pixels, x, lastY)) {
      whitePixels++;
    }
  }

  PixelTest<Pixels> detectFunc = isBlackPixel<Pixels>;
  if (whitePixels > filledLimit && blackPixels > filledLimit) {
    // Mixed fill found... don't crop anything
    return height;
  } else if (blackPixels > filledLimit) {
    detectFunc = isWhitePixel<Pixels>;
  }

  // Scan horizontal lines in search of filled lines
  for (y = height - 2; y > 0; y--) {
    uint32_t filledCount = 0;

    for (x = 0; x < width; x += 2) {
      if (detectFunc(pixels, x, y)) {
        filledCount++;
      }
    }

    if (filledCount > filledLimit) {
      // This line contains enough fill
      return y + 1;
    }
  }

  // No fill found... don't crop anything
  return height;
}

} // namespace

template <typename Pixels>
Rect findBorders(const Pixels& pixels, uint32_t width, uint32_t height) {
  uint32_t top = findBorderTop(pixels, width, height);
  uint32_t bottom = findBorderBottom(pixels, width, height);
  uint32_t left = findBorderLeft(pixels, width, height, top, bottom);
  uint32_t right = findBorderRight(pixels, width, height, top, bottom);

  return {.x = left, .y = top, .width = right - left, .height = bottom - top};
}

template Rect findBorders<GrayPixels>(const GrayPixels&, uint32_t, uint32_t);
template Rect findBorders<RgbaPixels>(const RgbaPixels&, uint32_t, uint32_t);

Rect findBorders(uint8_t* pixels, uint32_t width, uint32_t height) {
  return findBorders(GrayPixels{.pixels = pixels, .width = width}, width,
                     height);
}
