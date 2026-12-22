#ifndef IMAGEDECODER_BOX_BLOCK_SUMS_H
#define IMAGEDECODER_BOX_BLOCK_SUMS_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <variant>
#include <vector>

// Sums the interleaved 8-bit pixels of each of a number of sampleSize x
// sampleSize blocks and resolves every block to the average of its pixels.
// When the last component is alpha, colors are weighted by it so transparent
// pixels do not tint their block. `Sum` only has to hold the total of one
// block, so callers that keep many blocks at once can use a narrower type.
template <typename Sum> class BoxBlockSums {
public:
  // Whether `Sum` can hold the total of a whole block and round its average.
  static bool holdsBlocksOf(uint32_t sampleSize, bool lastComponentIsAlpha) {
    const uint64_t largestPixelSum = lastComponentIsAlpha ? 255 * 255 : 255;
    const uint64_t largestRounding = lastComponentIsAlpha ? 128 : 1;
    const uint64_t pixelCount = static_cast<uint64_t>(sampleSize) * sampleSize;
    return pixelCount <= std::numeric_limits<Sum>::max() /
                             (largestPixelSum + largestRounding);
  }

  BoxBlockSums(size_t blockCount, uint32_t sampleSize, uint32_t components,
               bool lastComponentIsAlpha)
      : components(components),
        colorComponents(lastComponentIsAlpha ? components - 1 : components),
        lastComponentIsAlpha(lastComponentIsAlpha), sampleSize(sampleSize),
        sums(blockCount * components) {
    if (!holdsBlocksOf(sampleSize, lastComponentIsAlpha)) {
      throw std::overflow_error("Downsampled block is too large to sum");
    }
    pixelCount = static_cast<Sum>(sampleSize) * sampleSize;
  }

  void add(size_t block, const uint8_t* pixel) {
    Sum* blockSums = sums.data() + block * components;
    const Sum weight = lastComponentIsAlpha ? pixel[colorComponents] : 1;
    for (uint32_t component = 0; component < colorComponents; ++component) {
      blockSums[component] += weight * pixel[component];
    }
    if (lastComponentIsAlpha) {
      blockSums[colorComponents] += weight;
    }
  }

  // Adds one source row of every block; `row` points at the first block's.
  void addRow(const uint8_t* row) {
    // Knowing the layout at compile time lets the four component images that
    // codecs hand out be summed a pixel at a time instead of a component.
    if (components == 4) {
      lastComponentIsAlpha ? addRowOf<4, true>(row) : addRowOf<4, false>(row);
      return;
    }
    const size_t blockCount = sums.size() / components;
    for (size_t block = 0; block < blockCount; ++block) {
      for (uint32_t pixel = 0; pixel < sampleSize; ++pixel) {
        add(block, row);
        row += components;
      }
    }
  }

  // Writes the average of a block whose every pixel has been added.
  void resolve(size_t block, uint8_t* output) const {
    const Sum* blockSums = sums.data() + block * components;
    const Sum colorWeight =
        lastComponentIsAlpha ? blockSums[colorComponents] : pixelCount;
    for (uint32_t component = 0; component < colorComponents; ++component) {
      output[component] =
          colorWeight == 0
              ? 0
              : static_cast<uint8_t>((blockSums[component] + colorWeight / 2) /
                                     colorWeight);
    }
    if (lastComponentIsAlpha) {
      output[colorComponents] = static_cast<uint8_t>(
          (blockSums[colorComponents] + pixelCount / 2) / pixelCount);
    }
  }

  void clear() { std::fill(sums.begin(), sums.end(), 0); }

private:
  template <uint32_t Components, bool LastIsAlpha>
  void addRowOf(const uint8_t* row) {
    Sum* const end = sums.data() + sums.size();
    for (Sum* blockSums = sums.data(); blockSums != end;
         blockSums += Components) {
      std::array<Sum, Components> total{};
      for (uint32_t pixel = 0; pixel < sampleSize; ++pixel) {
        const Sum weight = LastIsAlpha ? row[Components - 1] : 1;
        for (uint32_t component = 0; component < Components; ++component) {
          const bool isAlpha = LastIsAlpha && component == Components - 1;
          total[component] += isAlpha ? weight : weight * row[component];
        }
        row += Components;
      }
      for (uint32_t component = 0; component < Components; ++component) {
        blockSums[component] += total[component];
      }
    }
  }

  uint32_t components;
  uint32_t colorComponents;
  bool lastComponentIsAlpha;
  uint32_t sampleSize;
  Sum pixelCount;
  std::vector<Sum> sums;
};

// Sums no wider than one block of `sampleSize` needs.
using AnyBoxBlockSums =
    std::variant<BoxBlockSums<uint32_t>, BoxBlockSums<uint64_t>>;

inline AnyBoxBlockSums make_box_block_sums(size_t blockCount,
                                           uint32_t sampleSize,
                                           uint32_t components,
                                           bool lastComponentIsAlpha) {
  if (BoxBlockSums<uint32_t>::holdsBlocksOf(sampleSize, lastComponentIsAlpha)) {
    return BoxBlockSums<uint32_t>(blockCount, sampleSize, components,
                                  lastComponentIsAlpha);
  }
  return BoxBlockSums<uint64_t>(blockCount, sampleSize, components,
                                lastComponentIsAlpha);
}

#endif // IMAGEDECODER_BOX_BLOCK_SUMS_H
