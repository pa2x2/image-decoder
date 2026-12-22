#include "downsampling/box_downsampler.h"

#include <stdexcept>

BoxDownsampler::BoxDownsampler(uint32_t outputWidth, uint32_t sampleSize,
                               uint32_t components, bool lastComponentIsAlpha)
    : outputWidth(outputWidth), sampleSize(sampleSize), components(components),
      blocks(make_box_block_sums(outputWidth, sampleSize, components,
                                 lastComponentIsAlpha)) {}

void BoxDownsampler::addRow(const uint8_t* row) {
  if (addedRows == sampleSize) {
    throw std::logic_error("Downsampled block already has all its rows");
  }
  ++addedRows;
  std::visit([row](auto& sums) { sums.addRow(row); }, blocks);
}

void BoxDownsampler::writeRow(uint8_t* output) {
  if (addedRows != sampleSize) {
    throw std::logic_error("Downsampled block is missing rows");
  }
  std::visit(
      [&](auto& sums) {
        for (uint32_t block = 0; block < outputWidth; ++block) {
          sums.resolve(block, output);
          output += components;
        }
        sums.clear();
      },
      blocks);
  addedRows = 0;
}
