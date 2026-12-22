#include "rgba_region.h"

#include "downsampling/box_downsampler.h"

#include <vector>

void write_rgba_region(const uint8_t* region, size_t regionStride,
                       const ColorTransform& colors, bool hasAlpha,
                       uint8_t* outPixels, size_t outStride, Rect outRect,
                       uint32_t sampleSize) {
  if (sampleSize == 1) {
    for (uint32_t row = 0; row < outRect.height; ++row) {
      colors.apply(region + row * regionStride, outPixels + row * outStride,
                   outRect.width);
    }
    return;
  }
  BoxDownsampler downsampler(outRect.width, sampleSize, 4, hasAlpha);
  std::vector<uint8_t> sampledRow(static_cast<size_t>(outRect.width) * 4);
  for (uint32_t row = 0; row < outRect.height; ++row) {
    for (uint32_t blockRow = 0; blockRow < sampleSize; ++blockRow) {
      downsampler.addRow(region);
      region += regionStride;
    }
    downsampler.writeRow(sampledRow.data());
    colors.apply(sampledRow.data(), outPixels + row * outStride, outRect.width);
  }
}
